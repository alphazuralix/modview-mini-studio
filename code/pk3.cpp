// Filename:-	pk3.cpp
//
// Read-only zip (.pk3) reader. Only uses the central directory + raw inflate, no zip64.
//

#include "stdafx.h"
#include "includes.h"
#include <io.h>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include "zlib/zlib.h"
#include "pk3.h"

namespace {

struct Pk3Entry_t
{
	int			iPk3;			// index into g_Pk3Files
	unsigned	uLocalHdrOfs;
	unsigned	uCompSize;
	unsigned	uSize;
	unsigned short usMethod;	// 0 = stored, 8 = deflate
	std::string	strName;		// original case, forward slashes
};

typedef std::map<std::string, Pk3Entry_t> Pk3Map_t;	// key = lowercase local path

std::vector<std::string>	g_Pk3Files;
std::vector<long>			g_Pk3Sizes;				// file size of each, to reject damaged entries before reading them
std::vector<std::string>	g_Extras;				// pk3s mounted on top with Pk3_MountSingle, kept across a rescan
Pk3Map_t					g_Entries;
// files that exist only in memory (previews): they win over everything in the pk3s. tag = who put them there
struct Overlay_t { std::string tag, name, data; };
std::map<std::string, Overlay_t>	g_Overlay;		// key = lowercase local path
const char OVERLAY_NAME[] = "(preview)";

std::string					g_strMountedGamedir;	// lowercase, forward slashes, trailing slash

std::string Normalize( const char *ps )
{
	std::string s( ps ? ps : "" );
	for ( size_t i = 0; i < s.size(); i++ )
	{
		if ( s[i] == '\\' ) s[i] = '/';
		s[i] = (char)tolower( (unsigned char)s[i] );
	}
	return s;
}

std::string NormalizeDir( const char *ps )
{
	std::string s = Normalize( ps );
	if ( !s.empty() && s[s.size()-1] != '/' ) s += '/';
	return s;
}

// full path -> local key. Accepts already-local paths too. Returns false if the path is a full path outside the gamedir.
bool ToLocalKey( const char *psPath, std::string &strOut )
{
	if ( g_Entries.empty() || !psPath || !psPath[0] ) return false;

	std::string s = Normalize( psPath );

	if ( !g_strMountedGamedir.empty() && s.compare( 0, g_strMountedGamedir.size(), g_strMountedGamedir ) == 0 )
	{
		strOut = s.substr( g_strMountedGamedir.size() );
		return true;
	}

	// not under the gamedir. Reject anything that looks like a drive/absolute path, accept relative ones.
	if ( s.size() > 1 && s[1] == ':' ) return false;
	if ( s[0] == '/' ) return false;
	strOut = s;
	return true;
}

unsigned short RdU16( const unsigned char *p ) { return (unsigned short)( p[0] | (p[1] << 8) ); }
unsigned RdU32( const unsigned char *p ) { return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24); }

// Can a zip entry really unpack to this size? (deflate never does better than about 1032 : 1.) Damaged numbers would ask
// for gigabytes.
bool SizeOk( unsigned uComp, unsigned uSize ) { return uSize < 0x7FFFFFF0u && uComp < 0x7FFFFFF0u && uSize <= uComp * 1040ull + 1024; }

// returns files indexed, -1 on failure
// reads a zip's central directory (the list of its files); false if it isn't a readable zip
bool ReadCentralDirectory( const char *psPk3Path, std::vector<unsigned char> &cd, long &lFileLen )
{
	FILE *f = fopen( psPk3Path, "rb" );
	if ( !f ) return false;

	fseek( f, 0, SEEK_END );
	lFileLen = ftell( f );
	if ( lFileLen < 22 ) { fclose( f ); return false; }		// too small to be a zip (empty or damaged file)

	// find End Of Central Directory (last 22 bytes + up to 64K of comment)
	long lScan = lFileLen < 65557 ? lFileLen : 65557;
	std::vector<unsigned char> tail( lScan );
	fseek( f, lFileLen - lScan, SEEK_SET );
	if ( (long)fread( &tail[0], 1, lScan, f ) != lScan ) { fclose( f ); return false; }

	long lEocd = -1;
	for ( long i = lScan - 22; i >= 0; i-- )
	{
		if ( RdU32( &tail[i] ) == 0x06054b50 ) { lEocd = i; break; }
	}
	if ( lEocd < 0 ) { fclose( f ); return false; }

	unsigned uCdSize     = RdU32( &tail[lEocd + 12] );
	unsigned uCdOfs      = RdU32( &tail[lEocd + 16] );
	if ( uCdOfs == 0xFFFFFFFF || uCdSize == 0xFFFFFFFF )	// zip64, not supported
	{
		fclose( f );
		return false;
	}
	// a damaged directory must not make us allocate gigabytes or read past the end
	if ( uCdSize == 0 || (unsigned long long)uCdOfs + uCdSize > (unsigned long long)lFileLen )
	{
		fclose( f );
		return false;
	}

	cd.resize( uCdSize );
	fseek( f, uCdOfs, SEEK_SET );
	if ( fread( &cd[0], 1, uCdSize, f ) != uCdSize ) { fclose( f ); return false; }
	fclose( f );
	return true;
}

int IndexOnePk3( const char *psPk3Path )
{
	std::vector<unsigned char> cd;
	long lFileLen = 0;
	if ( !ReadCentralDirectory( psPk3Path, cd, lFileLen ) ) return -1;
	unsigned uCdSize = (unsigned)cd.size();

	int iPk3 = (int)g_Pk3Files.size();
	g_Pk3Files.push_back( psPk3Path );
	g_Pk3Sizes.push_back( lFileLen );

	int iIndexed = 0;
	unsigned uPos = 0;
	while ( uPos + 46 <= uCdSize && RdU32( &cd[uPos] ) == 0x02014b50 )
	{
		const unsigned char *p = &cd[uPos];
		unsigned short usMethod  = RdU16( p + 10 );
		unsigned uCompSize       = RdU32( p + 20 );
		unsigned uSize           = RdU32( p + 24 );
		unsigned short usNameLen = RdU16( p + 28 );
		unsigned short usExtra   = RdU16( p + 30 );
		unsigned short usComment = RdU16( p + 32 );
		unsigned uLocalOfs       = RdU32( p + 42 );

		if ( uPos + 46 + usNameLen > uCdSize ) break;

		std::string strName( (const char *)p + 46, usNameLen );
		for ( size_t i = 0; i < strName.size(); i++ ) if ( strName[i] == '\\' ) strName[i] = '/';

		if ( !strName.empty() && strName[strName.size()-1] != '/' && uCompSize != 0xFFFFFFFF && uSize != 0xFFFFFFFF
			&& (unsigned long long)uLocalOfs + uCompSize <= (unsigned long long)lFileLen )
		{
			Pk3Entry_t e;
			e.iPk3 = iPk3;
			e.uLocalHdrOfs = uLocalOfs;
			e.uCompSize = uCompSize;
			e.uSize = uSize;
			e.usMethod = usMethod;
			e.strName = strName;
			g_Entries[ Normalize( strName.c_str() ) ] = e;	// later pk3 overrides earlier
			iIndexed++;
		}

		uPos += 46 + usNameLen + usExtra + usComment;
	}

	return iIndexed;
}

// the overlay's files as entries of a pk3 that isn't there, so every lookup and listing finds them
void ApplyOverlay( void )
{
	if ( g_Overlay.empty() ) return;
	int iPk3 = -1;
	for ( size_t i = 0; i < g_Pk3Files.size(); i++ ) if ( g_Pk3Files[i] == OVERLAY_NAME ) iPk3 = (int)i;
	if ( iPk3 < 0 ) { iPk3 = (int)g_Pk3Files.size(); g_Pk3Files.push_back( OVERLAY_NAME ); g_Pk3Sizes.push_back( 0 ); }
	for ( std::map<std::string, Overlay_t>::const_iterator it = g_Overlay.begin(); it != g_Overlay.end(); ++it )
	{
		Pk3Entry_t e;
		e.iPk3 = iPk3; e.uLocalHdrOfs = 0; e.uCompSize = e.uSize = (unsigned)it->second.data.size(); e.usMethod = 0;
		e.strName = it->second.name;
		g_Entries[ it->first ] = e;
	}
}

}	// anonymous namespace

extern void RE_ModelBinCache_DeleteAll( void );		// r_model.cpp keeps the model files it read, by name

static bool IsModelFile( const std::string &strName )
{
	std::string s = Normalize( strName.c_str() );
	return s.size() > 4 && ( s.compare( s.size() - 4, 4, ".glm" ) == 0 || s.compare( s.size() - 4, 4, ".gla" ) == 0 );
}

void Pk3_SetOverlay( const char *psTag, const std::vector< std::pair<std::string,std::string> > &files )
{
	bool bModels = false;
	for ( size_t i = 0; i < files.size(); i++ ) bModels |= IsModelFile( files[i].first );
	for ( std::map<std::string, Overlay_t>::iterator it = g_Overlay.begin(); it != g_Overlay.end(); ++it ) if ( it->second.tag == psTag ) bModels |= IsModelFile( it->first );
	if ( bModels ) RE_ModelBinCache_DeleteAll();
	bool bGone = false;
	for ( std::map<std::string, Overlay_t>::iterator it = g_Overlay.begin(); it != g_Overlay.end(); )
	{
		if ( it->second.tag != psTag ) { ++it; continue; }
		bool bStays = false;
		for ( size_t i = 0; i < files.size() && !bStays; i++ ) bStays = Normalize( files[i].first.c_str() ) == it->first;
		if ( !bStays ) bGone = true;
		it = g_Overlay.erase( it );
	}
	for ( size_t i = 0; i < files.size(); i++ )
	{
		Overlay_t &o = g_Overlay[ Normalize( files[i].first.c_str() ) ];
		o.tag = psTag; o.name = files[i].first; o.data = files[i].second;
	}
	if ( bGone ) Pk3_Rescan();		// what the preview was hiding shows again
	else ApplyOverlay();
}

bool Pk3_InOverlay( const char *psPath )
{
	std::string key;
	return ToLocalKey( psPath, key ) && g_Overlay.count( key ) != 0;
}


void Pk3_Unmount( void )
{
	g_Pk3Files.clear();
	g_Pk3Sizes.clear();
	g_Extras.clear();
	g_Entries.clear();
	g_strMountedGamedir.clear();
}

void Pk3_Mount( const char *psGamedir )
{
	std::string strDir = NormalizeDir( psGamedir );
	if ( strDir == g_strMountedGamedir && !g_Pk3Files.empty() ) return;

	Pk3_Unmount();
	g_strMountedGamedir = strDir;
	if ( strDir.empty() ) return;

	std::vector<std::string> names;
	struct _finddata_t fi;
	intptr_t h = _findfirst( ( strDir + "*.pk3" ).c_str(), &fi );
	if ( h != -1 )
	{
		do
		{
			if ( !( fi.attrib & _A_SUBDIR ) ) names.push_back( fi.name );
		} while ( _findnext( h, &fi ) != -1 );
		_findclose( h );
	}

	// alphabetical, case-insensitive: later ones override earlier ones (assets0 < assets1 < zzz_mod)
	std::sort( names.begin(), names.end(), []( const std::string &a, const std::string &b ) { return Normalize( a.c_str() ) < Normalize( b.c_str() ); } );

	for ( size_t i = 0; i < names.size(); i++ )
	{
		IndexOnePk3( ( strDir + names[i] ).c_str() );
	}
	ApplyOverlay();
}

int Pk3_MountSingle( const char *psGamedir, const char *psPk3Path )
{
	std::string strDir = NormalizeDir( psGamedir );
	if ( strDir != g_strMountedGamedir )
	{
		Pk3_Unmount();
		g_strMountedGamedir = strDir;
	}
	int n = IndexOnePk3( psPk3Path );
	if ( n >= 0 ) g_Extras.push_back( psPk3Path );
	ApplyOverlay();
	return n;
}

void Pk3_Rescan( void )
{
	RE_ModelBinCache_DeleteAll();		// a new pk3 may hold another version of a model that was open
	if ( g_strMountedGamedir.empty() ) return;
	std::string dir = g_strMountedGamedir;
	std::vector<std::string> extras = g_Extras;
	Pk3_Unmount();
	Pk3_Mount( dir.c_str() );
	for ( size_t i = 0; i < extras.size(); i++ )
	{
		if ( IndexOnePk3( extras[i].c_str() ) >= 0 ) g_Extras.push_back( extras[i] );
	}
	ApplyOverlay();
}

// a mounted pk3 was moved or replaced by another file: read from the new one from now on
void Pk3_RenameMounted( const char *psOldPath, const char *psNewPath )
{
	std::string o = NormalizeDir( psOldPath ), n = psNewPath ? psNewPath : "";
	if ( !o.empty() && o[o.size()-1] == '/' ) o.erase( o.size() - 1 );
	for ( size_t i = 0; i < g_Extras.size(); i++ )
	{
		std::string e = NormalizeDir( g_Extras[i].c_str() );
		if ( !e.empty() && e[e.size()-1] == '/' ) e.erase( e.size() - 1 );
		if ( e == o ) g_Extras[i] = n;
	}
	Pk3_Rescan();
	extern void KillAllShaderFiles(void);		// re-read shader files from the pk3s as they are now
	KillAllShaderFiles();
}

bool Pk3_IsMountedFile( const char *psPath )
{
	std::string want = Normalize( psPath );
	for ( size_t i = 0; i < g_Pk3Files.size(); i++ )
	{
		if ( Normalize( g_Pk3Files[i].c_str() ) == want ) return true;
	}
	return false;
}

int Pk3_NumMounted( void ) { return (int)g_Pk3Files.size(); }
int Pk3_NumExtras( void ) { return (int)g_Extras.size(); }

std::string Pk3_SourceOf( const char *psPath )
{
	std::string key;
	if ( !ToLocalKey( psPath, key ) ) return "";
	Pk3Map_t::const_iterator it = g_Entries.find( key );
	if ( it == g_Entries.end() ) return "";
	std::string s = g_Pk3Files[it->second.iPk3];
	size_t slash = s.find_last_of( "/\\" );
	return slash == std::string::npos ? s : s.substr( slash + 1 );
}
std::vector<std::string> Pk3_ExtraList( void ) { return g_Extras; }

const char *Pk3_MountedGamedir( void ) { return g_strMountedGamedir.c_str(); }

int Pk3_FilesIn( const char *psPk3Path, std::vector<std::string> &out )
{
	out.clear();
	std::vector<unsigned char> cd;
	long lFileLen = 0;
	if ( !ReadCentralDirectory( psPk3Path, cd, lFileLen ) ) return -1;
	unsigned uPos = 0, uCdSize = (unsigned)cd.size();
	while ( uPos + 46 <= uCdSize && RdU32( &cd[uPos] ) == 0x02014b50 )
	{
		const unsigned char *p = &cd[uPos];
		unsigned short usNameLen = RdU16( p + 28 ), usExtra = RdU16( p + 30 ), usComment = RdU16( p + 32 );
		if ( uPos + 46 + usNameLen > uCdSize ) break;
		std::string strName( (const char *)p + 46, usNameLen );
		for ( size_t i = 0; i < strName.size(); i++ ) if ( strName[i] == '\\' ) strName[i] = '/';
		if ( !strName.empty() && strName[strName.size()-1] != '/' ) out.push_back( strName );
		uPos += 46 + usNameLen + usExtra + usComment;
	}
	return (int)out.size();
}

int Pk3_ListEntries( const char *psExtension, std::vector< std::pair<std::string,std::string> > &out )
{
	out.clear();
	std::string ext = Normalize( psExtension );
	for ( Pk3Map_t::const_iterator it = g_Entries.begin(); it != g_Entries.end(); ++it )
	{
		const std::string &key = it->first;
		if ( !ext.empty() && ( key.size() < ext.size() || key.compare( key.size() - ext.size(), ext.size(), ext ) != 0 ) ) continue;
		std::string strPk3 = g_Pk3Files[it->second.iPk3];
		size_t slash = strPk3.find_last_of( "/\\" );
		if ( slash != std::string::npos ) strPk3 = strPk3.substr( slash + 1 );
		out.push_back( std::make_pair( it->second.strName, strPk3 ) );
	}
	return (int)out.size();
}
int Pk3_NumEntries( void ) { return (int)g_Entries.size(); }

bool Pk3_Exists( const char *psPath )
{
	std::string key;
	return ToLocalKey( psPath, key ) && g_Entries.find( key ) != g_Entries.end();
}

long Pk3_Length( const char *psPath )
{
	std::string key;
	if ( !ToLocalKey( psPath, key ) ) return -1;
	Pk3Map_t::const_iterator it = g_Entries.find( key );
	return it == g_Entries.end() ? -1 : (long)it->second.uSize;
}

int Pk3_Read( const char *psPath, void **bufferptr )
{
	std::string key;
	if ( !ToLocalKey( psPath, key ) ) return -1;
	Pk3Map_t::const_iterator it = g_Entries.find( key );
	if ( it == g_Entries.end() ) return -1;
	const Pk3Entry_t &e = it->second;
	std::map<std::string, Overlay_t>::const_iterator ov = g_Overlay.find( key );
	if ( ov != g_Overlay.end() )
	{
		const std::string &d = ov->second.data;
		char *p = (char *)malloc( d.size() + 1 );
		if ( !p ) return -1;
		memcpy( p, d.data(), d.size() ); p[d.size()] = 0;
		*bufferptr = p;
		return (int)d.size();
	}
	if ( (unsigned long long)e.uLocalHdrOfs + e.uCompSize > (unsigned long long)g_Pk3Sizes[e.iPk3] || !SizeOk( e.uCompSize, e.uSize ) ) return -1;	// damaged entry

	FILE *f = fopen( g_Pk3Files[e.iPk3].c_str(), "rb" );
	if ( !f ) return -1;

	unsigned char hdr[30];
	fseek( f, e.uLocalHdrOfs, SEEK_SET );
	if ( fread( hdr, 1, 30, f ) != 30 || RdU32( hdr ) != 0x04034b50 ) { fclose( f ); return -1; }
	unsigned uDataOfs = e.uLocalHdrOfs + 30 + RdU16( hdr + 26 ) + RdU16( hdr + 28 );

	std::vector<unsigned char> comp( e.uCompSize ? e.uCompSize : 1 );
	fseek( f, uDataOfs, SEEK_SET );
	size_t uGot = e.uCompSize ? fread( &comp[0], 1, e.uCompSize, f ) : 0;
	fclose( f );
	if ( uGot != e.uCompSize ) return -1;

	unsigned char *out = (unsigned char *)malloc( (size_t)e.uSize + 1 );
	if ( !out ) return -1;
	out[e.uSize] = 0;

	if ( e.usMethod == 0 )
	{
		if ( e.uCompSize != e.uSize ) { free( out ); return -1; }
		memcpy( out, &comp[0], e.uSize );
	}
	else if ( e.usMethod == 8 )
	{
		z_stream zs;
		memset( &zs, 0, sizeof(zs) );
		if ( inflateInit2( &zs, -MAX_WBITS ) != Z_OK ) { free( out ); return -1; }
		zs.next_in = &comp[0];
		zs.avail_in = e.uCompSize;
		zs.next_out = out;
		zs.avail_out = e.uSize;
		// this old zlib's Z_FINISH is unreliable (can report Z_BUF_ERROR on a complete stream), so just run it
		// until it stops making progress and judge by whether the whole file came out
		int r = Z_OK;
		for ( int iPass = 0; iPass < 8 && r == Z_OK; iPass++ )
		{
			r = inflate( &zs, Z_SYNC_FLUSH );
		}
		uLong ulOut = zs.total_out;
		inflateEnd( &zs );
		if ( ( r != Z_STREAM_END && r != Z_OK && r != Z_BUF_ERROR ) || ulOut != e.uSize )
		{
			free( out );
			return -1;
		}
	}
	else
	{
		free( out );
		return -1;
	}

	*bufferptr = out;
	return (int)e.uSize;
}

// every file of one pk3 with its contents (folders left out), whether it is mounted or not; -1 if it can't be read
int Pk3_ExtractAll( const char *psPk3Path, std::vector< std::pair<std::string,std::string> > &out )
{
	out.clear();
	std::vector<unsigned char> cd;
	long lFileLen = 0;
	if ( !ReadCentralDirectory( psPk3Path, cd, lFileLen ) ) return -1;
	FILE *f = fopen( psPk3Path, "rb" );
	if ( !f ) return -1;
	unsigned uPos = 0, uCdSize = (unsigned)cd.size();
	bool bOk = true;
	while ( bOk && uPos + 46 <= uCdSize && RdU32( &cd[uPos] ) == 0x02014b50 )
	{
		const unsigned char *p = &cd[uPos];
		unsigned short usMethod = RdU16( p + 10 );
		unsigned uCompSize = RdU32( p + 20 ), uSize = RdU32( p + 24 ), uLocalOfs = RdU32( p + 42 );
		unsigned short usNameLen = RdU16( p + 28 ), usExtra = RdU16( p + 30 ), usComment = RdU16( p + 32 );
		if ( uPos + 46 + usNameLen > uCdSize ) break;
		std::string strName( (const char *)p + 46, usNameLen );
		for ( size_t i = 0; i < strName.size(); i++ ) if ( strName[i] == '\\' ) strName[i] = '/';
		uPos += 46 + usNameLen + usExtra + usComment;
		if ( strName.empty() || strName[strName.size()-1] == '/' ) continue;
		if ( (unsigned long long)uLocalOfs + 30 + uCompSize > (unsigned long long)lFileLen || !SizeOk( uCompSize, uSize ) ) { bOk = false; break; }

		unsigned char hdr[30];
		fseek( f, uLocalOfs, SEEK_SET );
		if ( fread( hdr, 1, 30, f ) != 30 || RdU32( hdr ) != 0x04034b50 ) { bOk = false; break; }
		std::vector<unsigned char> comp( uCompSize ? uCompSize : 1 );
		fseek( f, uLocalOfs + 30 + RdU16( hdr + 26 ) + RdU16( hdr + 28 ), SEEK_SET );
		if ( uCompSize && fread( &comp[0], 1, uCompSize, f ) != uCompSize ) { bOk = false; break; }

		std::string data;
		if ( usMethod == 0 ) data.assign( (const char *)&comp[0], uCompSize );
		else if ( usMethod == 8 )
		{
			data.resize( uSize );
			z_stream zs;
			memset( &zs, 0, sizeof(zs) );
			if ( inflateInit2( &zs, -MAX_WBITS ) != Z_OK ) { bOk = false; break; }
			zs.next_in = &comp[0]; zs.avail_in = uCompSize;
			zs.next_out = uSize ? (Bytef *)&data[0] : NULL; zs.avail_out = uSize;
			int r = Z_OK;
			for ( int iPass = 0; iPass < 8 && r == Z_OK; iPass++ ) r = inflate( &zs, Z_SYNC_FLUSH );
			uLong ulOut = zs.total_out;
			inflateEnd( &zs );
			if ( ( r != Z_STREAM_END && r != Z_OK && r != Z_BUF_ERROR ) || ulOut != uSize ) { bOk = false; break; }
		}
		else { bOk = false; break; }
		out.push_back( std::make_pair( strName, data ) );
	}
	fclose( f );
	if ( !bOk ) { out.clear(); return -1; }
	return (int)out.size();
}

std::string Pk3_SourcePathOf( const char *psPath )
{
	std::string key;
	if ( !ToLocalKey( psPath, key ) ) return "";
	Pk3Map_t::const_iterator it = g_Entries.find( key );
	return it == g_Entries.end() ? std::string() : g_Pk3Files[it->second.iPk3];
}

int Pk3_ListNames( const char *psDirFull, const char *psExtension, bool bWantDirs, char **ppList, int iCount, int iMax )
{
	std::string dirKey;
	if ( g_Entries.empty() ) return iCount;
	{
		std::string tmp( psDirFull ? psDirFull : "" );
		while ( !tmp.empty() && ( tmp[tmp.size()-1] == '\\' || tmp[tmp.size()-1] == '/' ) ) tmp.erase( tmp.size()-1 );
		tmp += '/';
		std::string s = Normalize( tmp.c_str() );
		if ( s.compare( 0, g_strMountedGamedir.size(), g_strMountedGamedir ) != 0 ) return iCount;
		dirKey = s.substr( g_strMountedGamedir.size() );	// "" for the gamedir root, else "models/players/"
	}

	std::string strExt = Normalize( psExtension );
	std::set<std::string> seen;		// lowercase names already added (this call)

	// anything already in the list (from the disk scan) counts as seen
	for ( int i = 0; i < iCount; i++ ) seen.insert( Normalize( ppList[i] ) );

	for ( Pk3Map_t::const_iterator it = g_Entries.lower_bound( dirKey ); it != g_Entries.end(); ++it )
	{
		const std::string &key = it->first;
		if ( key.compare( 0, dirKey.size(), dirKey ) != 0 ) break;	// map is sorted: we've left the directory

		std::string rest = key.substr( dirKey.size() );
		size_t slash = rest.find( '/' );
		std::string strOrig;
		std::string strLower;

		if ( bWantDirs )
		{
			if ( slash == std::string::npos ) continue;
			strLower = rest.substr( 0, slash );
			// recover original case for the directory name from the stored name
			strOrig = it->second.strName.substr( dirKey.size(), slash );
		}
		else
		{
			if ( slash != std::string::npos ) continue;
			if ( !strExt.empty() && strExt != "/" )
			{
				if ( rest.size() < strExt.size() || rest.compare( rest.size() - strExt.size(), strExt.size(), strExt ) != 0 ) continue;
			}
			strLower = rest;
			strOrig = it->second.strName.substr( dirKey.size() );
		}

		if ( !seen.insert( strLower ).second ) continue;
		if ( iCount >= iMax ) break;

		char *p = (char *)malloc( strOrig.size() + 1 );
		strcpy( p, strOrig.c_str() );
		ppList[iCount++] = p;
	}

	return iCount;
}
