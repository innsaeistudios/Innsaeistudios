// Loads InnsaeiGen.dll the way a host does and prints what Resolume would see. Windows/Wine only.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <ffgl/FFGL.h>

typedef FFMixed( __stdcall* PlugMain )( FFUInt32, FFMixed, FFInstanceID );

int main( int argc, char** argv )
{
	HMODULE dll = LoadLibraryA( argc > 1 ? argv[ 1 ] : "InnsaeiGen.dll" );
	if( !dll ) { printf( "LoadLibrary failed %lu\n", GetLastError() ); return 1; }
	auto plug = (PlugMain)GetProcAddress( dll, "plugMain" );
	if( !plug ) { printf( "no plugMain\n" ); return 1; }
	FFMixed in{}, r;
	r = plug( FF_GET_INFO, in, 0 );
	auto* info = (PluginInfoStruct*)r.PointerValue;
	printf( "id=%.4s name=%.16s type=%u api=%u.%u\n", info->PluginUniqueID, info->PluginName, info->PluginType, info->APIMajorVersion, info->APIMinorVersion );
	r = plug( FF_INITIALISE_V2, in, 0 );
	printf( "initialise=%u\n", r.UIntValue );
	in.UIntValue = FF_CAP_SET_TIME;
	printf( "cap set_time=%u\n", plug( FF_GET_PLUGIN_CAPS, in, 0 ).UIntValue );
	unsigned n = plug( FF_GET_NUM_PARAMETERS, FFMixed{}, 0 ).UIntValue;
	printf( "params=%u\n", n );
	for( unsigned i = 0; i < n; i++ )
	{
		in.UIntValue = i;
		const char* name = (const char*)plug( FF_GET_PARAMETER_NAME, in, 0 ).PointerValue;
		unsigned type    = plug( FF_GET_PARAMETER_TYPE, in, 0 ).UIntValue;
		FFMixed def      = plug( FF_GET_PARAMETER_DEFAULT, in, 0 );
		char group[ 64 ] = {};
		GetStringStruct gs{};
		gs.parameterNumber = i; gs.stringBuffer.address = group; gs.stringBuffer.maxToWrite = sizeof group - 1;
		FFMixed gin; gin.PointerValue = &gs;
		plug( FF_GET_PARAM_GROUP, gin, 0 );
		GetRangeStruct rs{}; rs.parameterNumber = i;
		FFMixed rin; rin.PointerValue = &rs;
		plug( FF_GET_RANGE, rin, 0 );
		printf( "  %2u %-20s type=%-3u group=%-9s", i, name ? name : "?", type, group );
		if( type == FF_TYPE_TEXT || type == FF_TYPE_FILE ) printf( " default=\"%s\"", def.PointerValue ? (const char*)def.PointerValue : "" );
		else { float f; memcpy( &f, &def.UIntValue, 4 ); printf( " default=%g range=[%g,%g]", f, rs.range.min, rs.range.max ); }
		unsigned ne = plug( FF_GET_NUM_PARAMETER_ELEMENTS, in, 0 ).UIntValue;
		if( type == FF_TYPE_OPTION && ne != FF_FAIL )
		{
			printf( " options=" );
			for( unsigned e = 0; e < ne; e++ )
			{
				GetParameterElementNameStruct es{ i, e };
				FFMixed ein; ein.PointerValue = &es;
				const char* en = (const char*)plug( FF_GET_PARAMETER_ELEMENT_NAME, ein, 0 ).PointerValue;
				printf( "%s%s", e ? "|" : "", en ? en : "?" );
			}
		}
		printf( "\n" );
	}
	return 0;
}
