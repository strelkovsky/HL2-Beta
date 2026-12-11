#ifndef MATERIALSYSTEM_OCCLUSIONQUERYMANAGER_H
#define MATERIALSYSTEM_OCCLUSIONQUERYMANAGER_H
#include "materialsystem/imaterialocclusionquery.h"
#include "materialsystem/ishaderocclusionquery.h"
#include "utlvector.h"

// Owns backend queries and keeps logical handles stable through device resets.
class COcclusionQueryManager : public IMaterialOcclusionQuery
{
 struct Slot { ShaderOcclusionQueryHandle_t query; unsigned int generation; bool used; bool begun; bool issued; Slot():query(0),generation(1),used(false),begun(false),issued(false) {} };
 CUtlVector<Slot> m_slots;
 IShaderOcclusionQuery *m_backend;
 Slot *Lookup( MaterialOcclusionQueryHandle_t h ) {
  unsigned int index=(h & 0xffffu); if (!index || index>m_slots.Count()) return NULL;
  Slot &s=m_slots[index-1]; return s.used && s.generation==(h>>16) ? &s : NULL;
 }
public:
 COcclusionQueryManager():m_backend(NULL) {}
 void SetBackend(IShaderOcclusionQuery *backend) { Release(); m_backend=backend; }
 void Release() {
  for (size_t i=0;i<m_slots.Count();++i) { Slot &s=m_slots[i]; if(s.query && m_backend) m_backend->Destroy(s.query); s.query=NULL; s.begun=false; s.issued=false; }
 }
 void Restore() {
  if (!m_backend) return;
  for (size_t i=0;i<m_slots.Count();++i) { Slot &s=m_slots[i]; if(s.used && !s.query) s.query=m_backend->Create(); }
 }
 void Shutdown() { Release(); m_backend=NULL; m_slots.RemoveAll(); }
 virtual MaterialOcclusionQueryHandle_t Create() {
  if (!m_backend) return INVALID_MATERIAL_OCCLUSION_QUERY;
  size_t i=0; for(;i<m_slots.Count() && m_slots[i].used;++i) {}
  if (i==m_slots.Count()) { if(i>=65535) return INVALID_MATERIAL_OCCLUSION_QUERY; m_slots.AddToTail(); }
  Slot &s=m_slots[i]; s.query=m_backend->Create();
  if(!s.query) return INVALID_MATERIAL_OCCLUSION_QUERY;
  s.used=true; s.begun=false; s.issued=false; return (s.generation<<16) | (unsigned int)(i+1);
 }
 virtual void Destroy(MaterialOcclusionQueryHandle_t h) {
  Slot *s=Lookup(h); if(!s) return; if(s->query && m_backend) m_backend->Destroy(s->query);
  s->query=NULL; s->used=false; s->begun=false; s->issued=false; s->generation=(s->generation%65535)+1;
 }
 virtual bool Begin(MaterialOcclusionQueryHandle_t h) {
  Slot *s=Lookup(h); if(!s || !s->query || !m_backend || s->begun || s->issued) return false;
  s->begun=m_backend->Begin(s->query); return s->begun;
 }
 virtual bool End(MaterialOcclusionQueryHandle_t h) {
  Slot *s=Lookup(h); if(!s || !s->query || !m_backend || !s->begun) return false;
  s->begun=false; s->issued=m_backend->End(s->query); return s->issued;
 }
 virtual int GetPixels(MaterialOcclusionQueryHandle_t h,bool flush) {
  Slot *s=Lookup(h); if(!s || !s->query || !m_backend || !s->issued) return MATERIAL_OCCLUSION_ERROR;
  int result=m_backend->GetPixels(s->query,flush); if(result!=MATERIAL_OCCLUSION_PENDING) s->issued=false; return result;
 }
};
#endif
