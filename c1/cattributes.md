# cattributes.obj: status

`src/c1/cattributes.cpp` holds all 26 functions of c1.dll's cattributes.obj. Custom attributes: CAttributeInfo (the built-in attribute attribute and user-defined attribute classes), target checks, application to symbols.

**26 of 26 written and compiling; 10 MATCH** (first draft). New declarations are in the file's "local declarations"
block (to merge into c1.h).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/cattributes.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1cattributes
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a632f0 | 240 | diff | bool __fastcall CheckCAttributeConsistency(class Symbol_t *, class CAttributeInfo *, class CAttributeInfo *); |
| 10a633e0 | 81 | diff | void __fastcall ApplyCAttributesToSymbol(class CAttributeInfo *, class Symbol_t *); |
| 10a63440 | 141 | diff | class CAttributeInfo * __fastcall ClaimCAttributes(struct Id_t *, class CAttributeInfo *, unsigned int, enum CAttributeUsage_e); |
| 10a634d0 | 84 | MATCH | enum CAttributeUsage_e __fastcall GetCAttributeTarget(struct Id_t *); |
| 10a63530 | 197 | diff | void __fastcall BeginCAttributeWithTag(class Symbol_t *, enum lifetime_e); |
| 10a63600 | 229 | diff | void __fastcall BeginCAttributeWithIdent(class spId_t const &, enum lifetime_e); |
| 10a636f0 | 69 | diff | void __fastcall ProcessCAttributeUnnamedArg(__int64); |
| 10a63740 | 55 | MATCH | void __fastcall ProcessCAttributeDefaultArg(struct s_tree *); |
| 10a63780 | 6 | MATCH | public: virtual unsigned int __thiscall CAttributeAttributeInfo::GetValidTargets(void) const; |
| 10a63790 | 3 | MATCH | public: virtual bool __thiscall CAttributeAttributeInfo::IsRepeatable(void) const; |
| 10a637a0 | 13 | diff | public: virtual struct Id_t * __thiscall CAttributeAttributeInfo::GetIdentifier(void) const; |
| 10a637b0 | 37 | MATCH | public: virtual void __thiscall CAttributeAttributeInfo::ProcessNamedArg(class spId_t const &, struct s_tree *); |
| 10a637e0 | 46 | diff | public: virtual void __thiscall CAttributeAttributeInfo::ProcessUnnamedArg(__int64); |
| 10a63810 | 46 | MATCH | public: virtual void __thiscall CAttributeAttributeInfo::ApplyToSymbol(class Symbol_t *); |
| 10a63840 | 27 | diff | public: virtual bool __thiscall CAttributeAttributeInfo::IsEqualTo(class CAttributeInfo *) const; |
| 10a63860 | 7 | diff | public: virtual unsigned int __thiscall CCustomAttributeInfo::GetValidTargets(void) const; |
| 10a63870 | 7 | MATCH | public: virtual struct Id_t * __thiscall CCustomAttributeInfo::GetIdentifier(void) const; |
| 10a63880 | 3 | MATCH | public: virtual bool __thiscall CCustomAttributeInfo::IsRepeatable(void) const; |
| 10a63890 | 503 | diff | public: virtual void __thiscall CCustomAttributeInfo::ProcessNamedArg(class spId_t const &, struct s_tree *); |
| 10a63a90 | 27 | MATCH | public: virtual void __thiscall CCustomAttributeInfo::ProcessUnnamedArg(__int64); |
| 10a63ab0 | 311 | diff | public: virtual bool __thiscall CCustomAttributeInfo::IsEqualTo(class CAttributeInfo *) const; |
| 10a63bf0 | 90 | diff | public: void __thiscall CCustomAttributeInfo::AddProperty(class Symbol_t *, struct s_tree *, char const *); |
| 10a63c50 | 90 | diff | public: void __thiscall CCustomAttributeInfo::AddProperty(class Symbol_t *, struct s_tree *, unsigned short const *); |
| 10a63cb0 | 97 | diff | public: void __thiscall CCustomAttributeInfo::AddProperty(class Symbol_t *, struct s_tree *, __int64); |
| 10a63d20 | 70 | MATCH | public: class CAttributePropertyInfo * __thiscall CCustomAttributeInfo::FindProperty(char const *); |
| 10a63d70 | 87 | diff | public: void __thiscall Symbol_t::SetCAttributes(class CAttributeInfo *); |

## Notes

- Also written: the static helper at 0x10a631c0 (ReportBadAttributeTarget, error 0xc2b plus a list of the valid target names;
  compiles, diff). It is not among the 26 sigs rows, so it is not counted below.
- Vtable order (read from the image at 0x10a834e8/0x10a834c8): IsRepeatable, GetIdentifier, ProcessNamedArg,
  ProcessUnnamedArg, GetValidTargets, ApplyToSymbol, IsEqualTo. CCustomAttributeInfo::ApplyToSymbol (0x10a223a0) is in another obj.
- The three AddProperty overloads: the original's allocation-failure path writes through a null pointer; ours does too in effect.
- The attribute-being-parsed globals (0x10a89817..0x10a8982c) and the target table (0x10a75138, 12-byte rows) are declared extern.
- The inlined diagnostic begin/end around error 0xc2b in 0x10a631c0 (anonymous-namespace DiagnosticState_t) is not reproduced.
