#pragma once

namespace Red
{
#pragma pack(push, 1)
struct TweakDBDataField
{
    void SetFlat(TweakDBID aFlatId)
    {
        id = aFlatId;
    }

    void Invalidate()
    {
        generation += 1;
    }

    void Invalidate(uint8_t aCurrent)
    {
        generation = aCurrent + 1;
    }

    TweakDBID id;             // 00
    SharedSpinLock lock;      // 08
    uint8_t generation;       // 09
    uint8_t pad0A[0xC - 0xA]; // 0A
};
#pragma pack(pop)
RED4EXT_ASSERT_SIZE(TweakDBDataField, 0xC);
}

namespace Raw
{
constexpr auto InitTweakDB = Core::RawFunc<
    /* addr = */ Red::AddressLib::TweakDB_Init,
    /* type = */ void (*)(void*, void*)>();

constexpr auto LoadTweakDB = Core::RawFunc<
    /* addr = */ Red::AddressLib::TweakDB_Load,
    /* type = */ void (*)(Red::TweakDB*, bool a2, Red::CString&)>();

constexpr auto TryLoadTweakDB = Core::RawFunc<
    /* addr = */ Red::AddressLib::TweakDB_TryLoad,
    /* type = */ bool (*)(void* a1, Red::TweakDB*, Red::CString&, void* a4, bool a5)>();

constexpr auto CreateRecord = Core::RawFunc<
    /* addr = */ Red::AddressLib::TweakDB_CreateRecord,
    /* type = */ void (*)(Red::TweakDB*, uint32_t, Red::TweakDBID)>();

constexpr auto CreateTweakDBID = Core::RawFunc<
    /* addr = */ Red::AddressLib::TweakDBID_Derive,
    /* type = */ void (*)(Red::TweakDBID* aOut, const Red::StringView& aSuffix, Red::TweakDBID aBase)>();
}
