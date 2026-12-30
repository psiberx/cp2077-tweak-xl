#include "Manager.hpp"
#include "Red/TweakDB/Raws.hpp"

Red::TweakDBManager::TweakDBManager()
    : TweakDBManager(Red::TweakDB::Get())
{
}

Red::TweakDBManager::TweakDBManager(Red::TweakDB* aTweakDb)
    : m_tweakDb(aTweakDb)
    , m_buffer(Core::MakeShared<Red::TweakDBBuffer>(m_tweakDb))
    , m_reflection(Core::MakeShared<Red::TweakDBReflection>(m_tweakDb))
{
}

Red::TweakDBManager::TweakDBManager(Core::SharedPtr<Red::TweakDBReflection> aReflection)
    : m_tweakDb(aReflection->GetTweakDB())
    , m_buffer(Core::MakeShared<Red::TweakDBBuffer>(m_tweakDb))
    , m_reflection(std::move(aReflection))
{
}

Red::Value<> Red::TweakDBManager::GetFlat(Red::TweakDBID aFlatId)
{
    int32_t offset;

    {
        std::shared_lock flatLockR(m_tweakDb->mutex00);
        auto* flat = m_tweakDb->flats.Find(aFlatId);

        if (flat == m_tweakDb->flats.End())
            return {};

        offset = flat->ToTDBOffset();
    }

    return m_buffer->GetValue(offset);
}

Red::Value<> Red::TweakDBManager::GetDefault(const Red::CBaseRTTIType* aType)
{
    if (!m_reflection->IsFlatType(aType))
        return {};

    return m_buffer->GetValue(m_buffer->AllocateDefault(aType));
}

Red::Handle<Red::TweakDBRecord> Red::TweakDBManager::GetRecord(Red::TweakDBID aRecordId)
{
    std::shared_lock recordLockR(m_tweakDb->mutex01);
    const auto* record = m_tweakDb->recordsByID.Get(aRecordId);

    if (record == nullptr)
        return {};

    return *reinterpret_cast<const Red::Handle<Red::TweakDBRecord>*>(record);
}

const Red::CClass* Red::TweakDBManager::GetRecordType(Red::TweakDBID aRecordId)
{
    std::shared_lock recordLockR(m_tweakDb->mutex01);
    const auto* record = m_tweakDb->recordsByID.Get(aRecordId);
    return record ? record->GetPtr()->GetType() : nullptr;
}

bool Red::TweakDBManager::IsFlatExists(Red::TweakDBID aFlatId)
{
    std::shared_lock flatLockR(m_tweakDb->mutex00);
    return m_tweakDb->flats.Find(aFlatId) != m_tweakDb->flats.End();
}

bool Red::TweakDBManager::IsRecordExists(Red::TweakDBID aRecordId)
{
    std::shared_lock recordLockR(m_tweakDb->mutex01);
    return m_tweakDb->recordsByID.Get(aRecordId) != nullptr;
}

Red::TweakDBManager::Result Red::TweakDBManager::SetFlat(Red::TweakDBID aFlatId, const Red::CBaseRTTIType* aType,
                                                         Red::Instance aInstance)
{
    if (!aFlatId.IsValid())
        return Result::InvalidID;

    if (!aInstance)
        return Result::InvalidValue;

    if (!m_reflection->IsFlatType(aType))
        return Result::InvalidType;

    return AssignFlat(m_tweakDb->flats, aFlatId, aType, aInstance, m_tweakDb->mutex00);
}

Red::TweakDBManager::Result Red::TweakDBManager::SetFlat(Red::TweakDBID aFlatId, const Red::Value<>& aData)
{
    return SetFlat(aFlatId, aData.type, aData.instance);
}

bool Red::TweakDBManager::CreateRecord(Red::TweakDBID aRecordId, const Red::CClass* aType)
{
    if (!aRecordId.IsValid() || IsRecordExists(aRecordId))
        return false;

    const auto recordInfo = m_reflection->GetRecordInfo(aType);

    if (!recordInfo)
        return false;

    Red::SortedUniqueArray<Red::TweakDBID> propFlats;
    propFlats.Reserve(recordInfo->props.size());
    InheritFlats(propFlats, aRecordId, recordInfo);

    {
        std::unique_lock flatLockRW(m_tweakDb->mutex00);
        m_tweakDb->flats.Insert(propFlats);
    }

    return CreateRecord(aRecordId, recordInfo);
}

bool Red::TweakDBManager::CloneRecord(Red::TweakDBID aRecordId, Red::TweakDBID aSourceId)
{
    if (!aRecordId.IsValid() || !aSourceId.IsValid())
        return false;

    if (IsRecordExists(aRecordId) || !IsRecordExists(aSourceId))
        return false;

    const auto recordType = GetRecordType(aSourceId);
    const auto recordInfo = m_reflection->GetRecordInfo(recordType);

    if (!recordInfo)
        return false;

    Red::SortedUniqueArray<Red::TweakDBID> propFlats;
    propFlats.Reserve(recordInfo->props.size());
    InheritFlats(propFlats, aRecordId, recordInfo, aSourceId);

    {
        std::unique_lock flatLockRW(m_tweakDb->mutex00);
        m_tweakDb->flats.Insert(propFlats);
    }

    return CreateRecord(aRecordId, recordInfo);
}

bool Red::TweakDBManager::InheritProps(Red::TweakDBID aRecordId, Red::TweakDBID aSourceId)
{
    if (!aRecordId.IsValid() || !aSourceId.IsValid())
        return false;

    if (!IsRecordExists(aRecordId) || !IsRecordExists(aSourceId))
        return false;

    const auto recordType = GetRecordType(aRecordId);
    const auto sourceType = GetRecordType(aSourceId);

    if (recordType != sourceType)
        return false;

    const auto recordInfo = m_reflection->GetRecordInfo(recordType);

    if (!recordInfo)
        return false;

    Red::SortedUniqueArray<Red::TweakDBID> propFlats;
    propFlats.Reserve(recordInfo->props.size());
    InheritFlats(propFlats, aRecordId, recordInfo, aSourceId);

    {
        std::unique_lock flatLockRW(m_tweakDb->mutex00);
        m_tweakDb->flats.Insert(propFlats);
    }

    return true;
}

bool Red::TweakDBManager::UpdateRecord(Red::TweakDBID aRecordId)
{
    if (!aRecordId.IsValid())
        return false;

    const auto record = GetRecord(aRecordId);

    if (!record)
        return false;

    return UpdateRecord(record);
}

void Red::TweakDBManager::RegisterEnum(Red::TweakDBID aRecordId)
{
    std::unique_lock _(m_mutex);
    m_knownEnums.insert(aRecordId);
}

void Red::TweakDBManager::RegisterName(const std::string& aName, const Red::CClass* aType)
{
    RegisterName(aName.data(), aName);
}

void Red::TweakDBManager::RegisterName(Red::TweakDBID aId, const std::string& aName, const Red::CClass* aType)
{
    CreateBaseName(aId, aName);
    CreateExtraNames(aId, aName, aType);
}

Red::TweakDBManager::BatchPtr Red::TweakDBManager::StartBatch()
{
    return Core::MakeShared<Batch>();
}

const Core::Set<Red::TweakDBID>& Red::TweakDBManager::GetFlats(const Red::TweakDBManager::BatchPtr& aBatch)
{
    return aBatch->flats;
}

Red::Value<> Red::TweakDBManager::GetFlat(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aFlatId)
{
    std::shared_lock flatLockR(aBatch->mutex);
    const auto& flat = aBatch->flats.find(aFlatId);

    if (flat == aBatch->flats.end())
        return {};

    return m_buffer->GetValue(flat->ToTDBOffset());
}

const Red::CClass* Red::TweakDBManager::GetRecordType(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aRecordId)
{
    auto recordType = GetRecordType(aRecordId);

    if (!recordType)
    {
        std::shared_lock batchLockR(aBatch->mutex);
        const auto it = aBatch->records.find(aRecordId);

        if (it != aBatch->records.end())
            recordType = it.value()->type;
    }

    return recordType;
}

bool Red::TweakDBManager::IsFlatExists(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aFlatId)
{
    if (IsFlatExists(aFlatId))
        return true;

    std::shared_lock batchLockR(aBatch->mutex);
    return aBatch->flats.contains(aFlatId);
}

bool Red::TweakDBManager::IsRecordExists(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aRecordId)
{
    if (IsRecordExists(aRecordId))
        return true;

    std::shared_lock batchLockR(aBatch->mutex);
    return aBatch->records.contains(aRecordId);
}

Red::TweakDBManager::Result Red::TweakDBManager::SetFlat(const Red::TweakDBManager::BatchPtr& aBatch,
                                                         Red::TweakDBID aFlatId, const Red::CBaseRTTIType* aType,
                                                         Red::Instance aInstance)
{
    return SetFlat(aBatch, aFlatId, {aType, aInstance});
}

Red::TweakDBManager::Result Red::TweakDBManager::SetFlat(const Red::TweakDBManager::BatchPtr& aBatch,
                                                         Red::TweakDBID aFlatId, const Red::Value<>& aValue)
{
    if (!aFlatId.IsValid())
        return Result::InvalidID;

    if (!aValue.instance)
        return Result::InvalidValue;

    if (!m_reflection->IsFlatType(aValue.type))
        return Result::InvalidType;

    return AssignFlat(aBatch, aFlatId, aValue);
}

bool Red::TweakDBManager::CreateRecord(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aRecordId,
                                       const Red::CClass* aType)
{
    if (!aRecordId.IsValid() || !aType || IsRecordExists(aBatch, aRecordId))
        return false;

    const auto recordInfo = m_reflection->GetRecordInfo(aType);

    if (!recordInfo)
        return false;

    std::unique_lock batchLockRW(aBatch->mutex);
    InheritFlats(aBatch, aRecordId, recordInfo);
    aBatch->records.emplace(aRecordId, recordInfo);

    return true;
}

bool Red::TweakDBManager::CloneRecord(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aRecordId,
                                      Red::TweakDBID aSourceId)
{
    if (!aRecordId.IsValid() || !aSourceId.IsValid())
        return false;

    if (IsRecordExists(aBatch, aRecordId) || !IsRecordExists(aBatch, aSourceId))
        return false;

    auto recordType = GetRecordType(aBatch, aSourceId);
    auto recordInfo = m_reflection->GetRecordInfo(recordType);

    if (!recordInfo)
        return false;

    std::unique_lock batchLockRW(aBatch->mutex);
    InheritFlats(aBatch, aRecordId, recordInfo, aSourceId);
    aBatch->records.emplace(aRecordId, recordInfo);

    return true;
}

bool Red::TweakDBManager::InheritProps(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aRecordId,
                                       Red::TweakDBID aSourceId)
{
    if (!aRecordId.IsValid() || !aSourceId.IsValid())
        return false;

    if (!IsRecordExists(aBatch, aRecordId) || !IsRecordExists(aBatch, aSourceId))
        return false;

    const auto recordType = GetRecordType(aBatch, aRecordId);
    const auto sourceType = GetRecordType(aBatch, aSourceId);

    if (recordType != sourceType)
        return false;

    auto recordInfo = m_reflection->GetRecordInfo(recordType);

    if (!recordInfo)
        return false;

    std::unique_lock batchLockRW(aBatch->mutex);
    InheritFlats(aBatch, aRecordId, recordInfo, aSourceId);

    return true;
}

bool Red::TweakDBManager::UpdateRecord(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aRecordId)
{
    if (!aRecordId.IsValid() || !IsRecordExists(aRecordId))
        return false;

    std::unique_lock batchLockRW(aBatch->mutex);

    if (aBatch->records.contains(aRecordId))
        return false;

    aBatch->records.emplace(aRecordId, nullptr);

    return true;
}

void Red::TweakDBManager::RegisterEnum(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aRecordId)
{
    RegisterEnum(aRecordId);
}

void Red::TweakDBManager::RegisterName(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aId,
                                       const std::string& aName)
{
    std::unique_lock batchLockRW(aBatch->mutex);
    aBatch->names.emplace(aId, aName);
}

void Red::TweakDBManager::CommitBatch(const BatchPtr& aBatch)
{
    std::unique_lock batchLockRW(aBatch->mutex);

    if (!aBatch->names.empty())
    {
        for (const auto& [id, name] : aBatch->names)
        {
            CreateBaseName(id, name);
        }
    }

    if (!aBatch->flats.empty())
    {
        SortedUniqueArray<TweakDBID> batchFlats;
        batchFlats.Reserve(static_cast<uint32_t>(aBatch->flats.size()));
        std::ranges::copy(aBatch->flats, batchFlats.entries);
        batchFlats.size = aBatch->flats.size();
        batchFlats.Sort();

        std::unique_lock flatLockRW(m_tweakDb->mutex00);
        m_tweakDb->flats.InsertOrAssign(batchFlats);
    }

    if (!aBatch->records.empty())
    {
        {
            std::unique_lock recordLockRW(m_tweakDb->mutex01);
            const auto newSize = m_tweakDb->recordsByID.size + aBatch->records.size();
            m_tweakDb->recordsByID.Reserve(newSize);
            m_tweakDb->recordsByType.Reserve(newSize);
        }

        for (const auto& [recordId, recordInfo] : aBatch->records)
        {
            if (const auto record = GetRecord(recordId))
            {
                UpdateRecord(record);
            }
            else if (recordInfo)
            {
                CreateRecord(recordId, recordInfo);
            }
        }
    }

    if (!aBatch->names.empty())
    {
        for (const auto& [id, name] : aBatch->names)
        {
            CreateExtraNames(id, name);
        }
    }

    aBatch->flats.clear();
    aBatch->records.clear();
    aBatch->names.clear();
}

template<class SharedLockable>
Red::TweakDBManager::Result Red::TweakDBManager::AssignFlat(Red::SortedUniqueArray<Red::TweakDBID>& aFlats,
                                                            Red::TweakDBID aFlatId, const Red::CBaseRTTIType* aType,
                                                            Red::Instance aInstance, SharedLockable& aMutex)
{
    int32_t offset = -1;

    {
        std::shared_lock flatLockR(aMutex);
        auto* flat = aFlats.Find(aFlatId);
        if (flat != aFlats.End())
        {
            offset = flat->ToTDBOffset();
        }
    }

    if (offset >= 0)
    {
        const auto value = m_buffer->GetValue(offset);

        if (value.type != aType)
            return Result::InvalidType;

        if (value.type->IsEqual(value.instance, aInstance))
            return Result::OK;
    }

    offset = m_buffer->AllocateValue(aType, aInstance);

    if (offset < 0)
        return Result::Unallocated;

    aFlatId.SetTDBOffset(offset);

    {
        std::unique_lock flatLockRW(aMutex);
        aFlats.InsertOrAssign(aFlatId);
    }

    return Result::OK;
}

void Red::TweakDBManager::InheritFlats(RED4ext::SortedUniqueArray<Red::TweakDBID>& aFlats, Red::TweakDBID aRecordId,
                                       const Red::TweakDBRecordInfo* aRecordInfo)
{
    for (const auto& propInfo : aRecordInfo->props)
    {
        if (!propInfo->dataOffset)
            continue;

        auto propFlat = Red::TweakDBID(aRecordId, propInfo->appendix);
        auto propDefault = propInfo->defaultValue;

        if (propDefault < 0)
        {
            propDefault = m_buffer->AllocateDefault(propInfo->type);
        }

        propFlat.SetTDBOffset(propDefault);

        aFlats.Emplace(propFlat);
    }
}

void Red::TweakDBManager::InheritFlats(RED4ext::SortedUniqueArray<Red::TweakDBID>& aFlats, Red::TweakDBID aRecordId,
                                       const Red::TweakDBRecordInfo* aRecordInfo, Red::TweakDBID aSourceId)
{
    std::shared_lock flatLockR(m_tweakDb->mutex00);

    for (const auto& propInfo : aRecordInfo->props)
    {
        const auto baseId = aSourceId + propInfo->appendix;
        const auto* baseFlat = aFlats.Find(baseId);

        if (baseFlat == aFlats.End())
        {
            baseFlat = m_tweakDb->flats.Find(baseId);
            if (baseFlat == m_tweakDb->flats.End())
                continue;
        }

        auto propFlat = aRecordId + propInfo->appendix;
        propFlat.SetTDBOffset(baseFlat->ToTDBOffset());

        aFlats.Emplace(propFlat);
    }
}

Red::TweakDBManager::Result Red::TweakDBManager::AssignFlat(const Red::TweakDBManager::BatchPtr& aBatch,
                                                            Red::TweakDBID aFlatId, const Red::Value<>& aValue)
{
    std::unique_lock batchLockRW(aBatch->mutex);

    const auto& flat = aBatch->flats.find(aFlatId);
    int32_t offset = -1;

    if (flat != aBatch->flats.end())
    {
        offset = flat->ToTDBOffset();

        const auto value = m_buffer->GetValue(offset);

        if (value.type != aValue.type)
            return Result::InvalidType;

        if (value.type->IsEqual(value.instance, aValue.instance))
            return Result::OK;
    }

    offset = m_buffer->AllocateValue(aValue);

    if (offset < 0)
        return Result::Unallocated;

    aFlatId.SetTDBOffset(offset);

    if (flat != aBatch->flats.end())
    {
        const_cast<Red::TweakDBID&>(*flat) = aFlatId;
    }
    else
    {
        aBatch->flats.insert(aFlatId);
    }

    return Result::OK;
}

void Red::TweakDBManager::InheritFlats(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aRecordId,
                                       const Red::TweakDBRecordInfo* aRecordInfo)
{
    for (const auto& propInfo : aRecordInfo->props)
    {
        if (!propInfo->dataOffset)
            continue;

        auto propFlat = Red::TweakDBID(aRecordId, propInfo->appendix);

        if (!aBatch->flats.contains(propFlat))
        {
            auto propDefault = propInfo->defaultValue;

            if (propDefault < 0)
            {
                propDefault = m_buffer->AllocateDefault(propInfo->type);
            }

            propFlat.SetTDBOffset(propDefault);

            aBatch->flats.insert(propFlat);
        }
    }
}

void Red::TweakDBManager::InheritFlats(const Red::TweakDBManager::BatchPtr& aBatch, Red::TweakDBID aRecordId,
                                       const Red::TweakDBRecordInfo* aRecordInfo, Red::TweakDBID aSourceId)
{
    std::shared_lock flatLockR(m_tweakDb->mutex00);

    for (const auto& propInfo : aRecordInfo->props)
    {
        auto propFlat = aRecordId + propInfo->appendix;

        const auto baseId = aSourceId + propInfo->appendix;
        const auto baseFlat = aBatch->flats.find(baseId);
        if (baseFlat != aBatch->flats.end())
        {
            propFlat.SetTDBOffset(baseFlat->ToTDBOffset());
        }
        else
        {
            auto commitedFlat = m_tweakDb->flats.Find(baseId);
            if (commitedFlat != m_tweakDb->flats.End())
            {
                propFlat.SetTDBOffset(commitedFlat->ToTDBOffset());
            }
        }

        if (propFlat.HasTDBOffset())
        {
            aBatch->flats.insert(propFlat);
        }
    }
}

bool Red::TweakDBManager::CreateRecord(TweakDBID aRecordId, const TweakDBRecordInfo* aRecordInfo)
{
    auto record = MakeScriptedHandle<TweakDBRecord>(aRecordInfo->type);
    record->recordID = aRecordId;

    for (const auto& propInfo : aRecordInfo->props)
    {
        if (auto dataField = propInfo->GetDataFieldPtr(record))
        {
            dataField->SetFlat(aRecordId + propInfo->appendix);
            dataField->Invalidate(m_tweakDb->unk160);
        }
    }

    if (auto enumField = aRecordInfo->GetEnumFieldPtr(record))
    {
        const auto enumNameFlatId = TweakDBID(aRecordId, ".enumName");
        if (auto enumNameFlat = GetFlat(enumNameFlatId))
        {
            auto enumName = enumNameFlat.As<CName>();
            if (enumNameFlat.type->GetName() == ERTDBFlatType::String)
            {
                enumName = enumNameFlat.As<CString>().c_str();
            }
            if (enumName)
            {
                for (auto i = 0; i < aRecordInfo->enumFieldType->hashList.size(); ++i)
                {
                    if (aRecordInfo->enumFieldType->hashList[i] == enumName)
                    {
                        *enumField = static_cast<uint32_t>(aRecordInfo->enumFieldType->valueList[i]);
                        break;
                    }
                }
            }
        }
    }

    {
        std::unique_lock recordLockRW(m_tweakDb->mutex01);
        m_tweakDb->recordsByID.InsertOrAssign(aRecordId, record);
        m_tweakDb->recordsByType.Get(const_cast<CClass*>(aRecordInfo->type))->PushBack(record);
    }

    return true;
}

bool Red::TweakDBManager::UpdateRecord(TweakDBRecord* aRecord)
{
    const auto recordInfo = m_reflection->GetRecordInfo(aRecord->GetNativeType());

    if (!recordInfo)
    {
        std::unique_lock recordLockRW(m_tweakDb->mutex01);
        return m_tweakDb->UpdateRecord(aRecord);
    }

    for (const auto& propInfo : recordInfo->props)
    {
        if (auto dataField = propInfo->GetDataFieldPtr(aRecord))
        {
            dataField->Invalidate(m_tweakDb->unk160);
        }
    }

    return true;
}

void Red::TweakDBManager::CreateBaseName(Red::TweakDBID aId, const std::string& aName)
{
    Raw::CreateTweakDBID(&aId, aName.c_str(), {});

    {
        std::unique_lock _(m_mutex);
        m_knownNames[aId] = aName;
    }
}

void Red::TweakDBManager::CreateExtraNames(Red::TweakDBID aId, const std::string& aName, const Red::CClass* aType)
{
    const auto recordInfo = m_reflection->GetRecordInfo(aType ? aType : GetRecordType(aId));

    if (!recordInfo)
        return;

    std::unique_lock _(m_mutex);

    for (const auto& propInfo : recordInfo->props)
    {
        const auto propId = aId + propInfo->appendix;
        const auto propName = aName + propInfo->appendix;

        auto it = m_knownNames.find(propId);
        if (it != m_knownNames.end() && it->second != propName)
        {
            m_conflictNames[propId] = {it->second, propName};
            continue;
        }

        m_knownNames[propId] = propName;

        if (propInfo->dataOffset)
        {
            Raw::CreateTweakDBID(&aId, propInfo->appendix.c_str(), propId);
        }
        else if (IsFlatExists(propId))
        {
            Red::TweakDBID empty;
            Raw::CreateTweakDBID(&empty, propName.c_str(), propId);
        }
    }
}

std::string_view Red::TweakDBManager::GetName(Red::TweakDBID aId)
{
    {
        std::shared_lock _(m_mutex);

        auto it = m_knownNames.find(aId);
        if (it != m_knownNames.end())
            return it->second;
    }

    std::unique_lock _(m_mutex);

    auto debugName = m_reflection->ToString(aId);
    if (!debugName.empty())
    {
        auto it = m_knownNames.emplace(aId, debugName).first;
        return it->second;
    }

    auto hashName = std::format("<TDBID:{:08X}:{:02X}>", aId.name.hash, aId.name.length);
    auto it = m_knownNames.emplace(aId, hashName).first;
    return it->second;
}

const Core::Set<Red::TweakDBID>& Red::TweakDBManager::GetEnums()
{
    std::shared_lock _(m_mutex);

    return m_knownEnums;
}

const Core::Map<Red::TweakDBID, std::pair<std::string, std::string>>& Red::TweakDBManager::GetConflicts()
{
    std::shared_lock _(m_mutex);

    return m_conflictNames;
}

Red::TweakDB* Red::TweakDBManager::GetTweakDB()
{
    return m_tweakDb;
}

const Core::SharedPtr<Red::TweakDBBuffer>& Red::TweakDBManager::GetBuffer() const
{
    return m_buffer;
}

const Core::SharedPtr<Red::TweakDBReflection>& Red::TweakDBManager::GetReflection() const
{
    return m_reflection;
}
