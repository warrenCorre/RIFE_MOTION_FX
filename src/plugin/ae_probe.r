// Tells After Effects what the plug-in is before it loads the code. The fields are described in Adobe's SDK guide, "PiPL Resources".
#include "AEConfig.h"
#include "AE_EffectVers.h"
#include "plugin/ae_probe_ids.h"

resource 'PiPL' (16000) {
	{
		Kind { AEEffect },
		Name { RMFX_NAME },
		Category { RMFX_CATEGORY },
		CodeWin64X86 { "EffectMain" },
		AE_PiPL_Version { 2, 0 },
		AE_Effect_Spec_Version { PF_PLUG_IN_VERSION, PF_PLUG_IN_SUBVERS },
		AE_Effect_Version { RMFX_VERSION },
		AE_Effect_Info_Flags { 0 },
		AE_Effect_Global_OutFlags { RMFX_OUT_FLAGS },
		AE_Effect_Global_OutFlags_2 { RMFX_OUT_FLAGS2 },
		AE_Effect_Match_Name { RMFX_MATCH_NAME },
		AE_Reserved_Info { 8 },
		AE_Effect_Support_URL { RMFX_URL }
	}
};
