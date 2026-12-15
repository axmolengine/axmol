/****************************************************************************
 Copyright (c) 2013 cocos2d-x.org
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#pragma once

#include <stdint.h>
#include "sceneext/SceneExtMacros.h"

#pragma pack(4)

namespace ax::ext
{

enum CocoValueType
{
    kNullType   = 0,
    kFalseType  = 1,
    kTrueType   = 2,
    kObjectType = 3,
    kArrayType  = 4,
    kStringType = 5,
    kNumberType = 6
};

class CocoLoader;

struct SCNEXT_API stExpCocoAttribDesc
{
    char m_cTypeName;
    uint32_t m_szName;

public:
    char* GetName(CocoLoader* pCoco);
};

struct SCNEXT_API stExpCocoObjectDesc
{
    unsigned char m_cAttribNum;
    uint32_t m_szName;
    uint32_t m_pAttribDescArray;

public:
    char* GetName(CocoLoader* pCoco);
    int GetAttribNum();
    stExpCocoAttribDesc* GetAttribDescArray(CocoLoader* pCoco);
};

struct SCNEXT_API stExpCocoNode
{
public:
    int16_t m_ObjIndex;
    int16_t m_AttribIndex;
    unsigned char m_ChildNum;
    uint32_t m_szValue;
    uint32_t m_ChildArray;

public:
    CocoValueType GetType(CocoLoader* pCoco);
    char* GetName(CocoLoader* pCoco);
    char* GetValue(CocoLoader* pCoco);
    int GetChildNum();
    stExpCocoNode* GetChildArray(CocoLoader* pCoco);

public:
    void WriteJson(CocoLoader* pCoco,
                   void* pFileName         = nullptr,
                   int vLayer              = 0,
                   bool bEndNode           = false,
                   bool bParentNodeIsArray = false);
};

struct SCNEXT_API stCocoFileHeader
{
    char m_FileDesc[32];
    char m_Version[32];
    uint32_t m_nDataSize;
    uint32_t m_nCompressSize;
    uint32_t m_ObjectCount;
    uint32_t m_lAttribMemAddr;
    uint32_t m_CocoNodeMemAddr;
    uint32_t m_lStringMemAddr;
};

class SCNEXT_API CocoLoader
{
    stCocoFileHeader* m_pFileHeader;
    stExpCocoNode* m_pRootNode;
    stExpCocoObjectDesc* m_pObjectDescArray;
    char* m_pMemoryBuff;

public:
    CocoLoader();
    ~CocoLoader();

public:
    bool ReadCocoBinBuff(char* pBinBuff);
    stCocoFileHeader* GetFileHeader() { return m_pFileHeader; }
    stExpCocoNode* GetRootCocoNode() { return m_pRootNode; }
    stExpCocoObjectDesc* GetCocoObjectDescArray() { return m_pObjectDescArray; }
    char* GetMemoryAddr_AttribDesc();
    char* GetMemoryAddr_CocoNode();
    char* GetMemoryAddr_String();
};

}  // namespace ax::ext

#pragma pack()
