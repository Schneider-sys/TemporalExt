#include "Core/TechnoUtils.h"

#include <FootClass.h>
#include <TechnoClass.h>

namespace TemporalExt::Techno
{
	bool IsAliveInArray(const TechnoClass* pTechno)
	{
		if (!pTechno)
			return false;

		for (TechnoClass* pCurrent : TechnoClass::Array)
		{
			if (pCurrent == pTechno)
				return true;
		}
		return false;
	}
}
