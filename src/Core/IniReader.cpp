#include "Core/IniReader.h"

#include <cstdio>
#include <cstdlib>

namespace TemporalExt::Ini
{
	bool Reader::ReadString(const char* pSection, const char* pKey, std::string& out) const
	{
		if (!m_pIni)
			return false;

		char buffer[512] = {};
		m_pIni->ReadString(pSection, pKey, "", buffer, sizeof(buffer));
		if (!buffer[0])
			return false;

		out = buffer;
		return true;
	}

	bool Reader::ReadBool(const char* pSection, const char* pKey, bool defaultValue) const
	{
		std::string text;
		if (!ReadString(pSection, pKey, text))
			return defaultValue;
		if (text == "yes" || text == "YES" || text == "true" || text == "1")
			return true;
		if (text == "no" || text == "NO" || text == "false" || text == "0")
			return false;
		return defaultValue;
	}

	int Reader::ReadInt(const char* pSection, const char* pKey, int defaultValue) const
	{
		std::string text;
		if (!ReadString(pSection, pKey, text))
			return defaultValue;
		return atoi(text.c_str());
	}

	float Reader::ReadFloat(const char* pSection, const char* pKey, float defaultValue) const
	{
		std::string text;
		if (!ReadString(pSection, pKey, text))
			return defaultValue;
		return static_cast<float>(atof(text.c_str()));
	}

	bool Reader::ReadDouble(const char* pSection, const char* pKey, double& out) const
	{
		std::string text;
		if (!ReadString(pSection, pKey, text))
			return false;
		return std::sscanf(text.c_str(), "%lf", &out) == 1;
	}

	bool Reader::ReadColor(const char* pSection, const char* pKey, ColorStruct& out) const
	{
		std::string text;
		if (!ReadString(pSection, pKey, text))
			return false;

		int r = -1, g = -1, b = -1;
		if (std::sscanf(text.c_str(), "%d,%d,%d", &r, &g, &b) != 3)
			return false;
		if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255)
			return false;

		out.R = static_cast<BYTE>(r);
		out.G = static_cast<BYTE>(g);
		out.B = static_cast<BYTE>(b);
		return true;
	}

	bool Reader::ReadPoint2D(const char* pSection, const char* pKey, int& x, int& y) const
	{
		std::string text;
		if (!ReadString(pSection, pKey, text))
			return false;
		return std::sscanf(text.c_str(), "%d,%d", &x, &y) == 2;
	}

	bool Reader::SectionExists(const char* pSection) const
	{
		// INIClass::Exists(section, nullptr) 等价于 GetSection(section) != nullptr。
		return m_pIni && m_pIni->Exists(pSection, nullptr);
	}
}
