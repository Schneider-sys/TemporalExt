#pragma once

#include <CCINIClass.h>

#include <string>

// 对引擎 CCINIClass 的薄封装。
//
// 所有配置都来自 TypeClass::LoadFromINI 传入的 pINI（即引擎已经加载并展开
// 过 Ares `[#include]` / Phobos `[$Include]` 的 rules INI 对象），不再直接读磁盘。
// 这里只保留与原实现相同的字符串解析规则（yes/YES/true/1、atoi/atof、sscanf 等），
// 以保证改读 pINI 后各键的默认值与数值语义不变。
namespace TemporalExt::Ini
{
	class Reader
	{
	public:
		explicit Reader(CCINIClass* pIni) : m_pIni(pIni) {}

		bool IsValid() const { return m_pIni != nullptr; }

		// 键不存在或值为空串时返回 false（与旧版读盘实现的语义一致）。
		bool ReadString(const char* pSection, const char* pKey, std::string& out) const;
		bool ReadBool(const char* pSection, const char* pKey, bool defaultValue) const;
		int ReadInt(const char* pSection, const char* pKey, int defaultValue) const;
		float ReadFloat(const char* pSection, const char* pKey, float defaultValue) const;
		bool ReadDouble(const char* pSection, const char* pKey, double& out) const;
		bool ReadColor(const char* pSection, const char* pKey, ColorStruct& out) const;
		bool ReadPoint2D(const char* pSection, const char* pKey, int& x, int& y) const;
		bool SectionExists(const char* pSection) const;

	private:
		CCINIClass* m_pIni;
	};
}
