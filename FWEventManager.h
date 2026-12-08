#ifndef FWVsdEventManager_h
#define FWVsdEventManager_h

#include <thread>
#include <mutex>
#include <chrono>
#include <condition_variable>
#include <unordered_map>

#include <ROOT/REveElement.hxx>

class CollectionManager;
class FWProvider;
class FWTriggerTable;
class FWTriggerFilter;


class EventManager : public ROOT::Experimental::REveElement
{
private:
   CollectionManager    *m_collectionMng{nullptr};
   FWProvider           *m_event{nullptr};
   FWTriggerTable       *m_triggerTable{nullptr}; // null if the provider has no triggers
   FWTriggerFilter      *m_triggerFilter{nullptr}; // null if the data has no trigger results
   std::chrono::duration<double> m_deltaTime;
   std::thread *m_timerThread{nullptr};
   std::mutex m_mutex;
   std::condition_variable m_CV;
   bool m_autoplay{false};
   bool m_darkMode{false};
   float m_planeAngle{0.f};
   // remembers the RhoZ projection plane angle set for each event
   std::unordered_map<Long64_t, float> m_planeAngleByEvent;

   // fish-eye distortion (Transform panel); the strengths must match the
   // values applied in evd_main.cc (doFishEyeDistortion)
   float m_rhoZDistortionStrength{0.f};
   float m_rhoZDistortionRadius{310.f};
   float m_rPhiDistortionStrength{0.f};
   float m_rPhiDistortionRadius{310.f};


public:
   EventManager(CollectionManager* m, FWProvider* e):REveElement("EventManager"), m_collectionMng(m), m_event(e) {}
   virtual ~EventManager() {}

   // refreshed on every event change
   void SetTriggerTable(FWTriggerTable *t) { m_triggerTable = t; }
 int WriteCoreJson(nlohmann::json &j, int rnr_offset) override;
   virtual void GotoEvent(int id);

  void UpdateTitle();

   virtual void NextEvent();
   virtual void PreviousEvent();

   void autoplay_scheduler();

   void autoplay(bool x);

   void playdelay(int x);
   void FilterPublished(const char* data);

   // trigger filter (HLT / L1), see FWTriggerFilter.h
   void InitTriggers();
   void setTriggerFilter(const char *expr, bool enabled);

   // projections
   void setPlaneRotation(float angle, bool project = true);

   // fish-eye distortion (Transform panel)
   void setRhoZDistortionStrength(float s);
   void setRhoZDistortionRadius(float r);
   void setRPhiDistortionStrength(float s);
   void setRPhiDistortionRadius(float r);

   // dark mode: black background in the GL viewers; the GUI follows with a dark theme
   void setDarkMode(bool x);
};

#endif