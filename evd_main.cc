#include "TApplication.h"
#include "FWProvider.h"
////////////////////////////////////////////////////#include "TApplication.h"
#include "TKey.h"
#include "TEnv.h"

#include "ROOT/REveManager.hxx"
#include "ROOT/RWebWindowsManager.hxx"
#include "ROOT/REveScalableStraightLineSet.hxx"
#include <ROOT/REveGeoShape.hxx>
#include <ROOT/REveProjectionBases.hxx>
#include <ROOT/REveProjectionAxis.hxx>
#include <ROOT/REveProjectionManager.hxx>
#include <ROOT/REveScene.hxx>
#include <ROOT/REveTableProxyBuilder.hxx>
#include <ROOT/REveTableInfo.hxx>
#include <ROOT/REveTrack.hxx>
#include <ROOT/REveTrackPropagator.hxx>
#include <ROOT/REveViewer.hxx>
#include <ROOT/REveWindowManager.hxx>
#include <ROOT/REveViewContext.hxx>
#include <ROOT/REveDataCollection.hxx>
#include <ROOT/REveSelection.hxx>
#include <ROOT/REveStraightLineSet.hxx>
#include <ROOT/REveManager.hxx>
#include <ROOT/REveGeoShapeExtract.hxx>
#include <ROOT/REveText.hxx>
#include "TROOT.h"

#include "FWCollectionManager.h"
#include "FWEventManager.h"
#include "FWInvMassDialog.cc"
#include "FWTriggerTable.h"

// globals
//ROOT::Experimental::REveManager* eveMng;
ROOT::Experimental::REveProjectionManager* mngRhoZ;
ROOT::Experimental::REveProjectionManager* mngRhoZGeo;
ROOT::Experimental::REveProjectionManager* mngRPhi;
ROOT::Experimental::REveProjectionAxis* axisRPhi;
ROOT::Experimental::REveProjectionAxis* axisRhoZ;
FWTriggerTable *triggerTable = nullptr; // only when the provider has triggers
ROOT::Experimental::REveViewContext* viewContext;
ROOT::Experimental::REveCaloDataHist* caloData;

// directory with ui5/ and data/, so the event display can run from elsewhere
std::string g_evdBaseDir = ".";

////////////////////////////////////////////////////

using namespace ROOT::Experimental;

void printElements(REveElement* p, bool recurse) {
   printf("Printing children of %s\n", p->GetCName());
   for (auto c : p->RefChildren())
   {
      printf( "child %s parent %s \n", c->GetCName(), p->GetCName());
      if (recurse)
       printElements(c, recurse);
   }

}


class FWSelectionDeviator : public REveSelection::Deviator {
public:
   FWSelectionDeviator() {}

   using REveSelection::Deviator::DeviateSelection;
   bool DeviateSelection(REveSelection *selection, REveElement *el, bool multi, bool secondary,
                         const std::set<int> &secondary_idcs)
   {
      if (el) {
         auto *colItems = dynamic_cast<REveDataItemList *>(el);
         if (colItems) {
            // std::cout << "Deviate RefSelected=" << colItems->RefSelectedSet().size() << " passed set " << secondary_idcs.size() << "\n";
            ExecuteNewElementPicked(selection, colItems, multi, true, colItems->RefSelectedSet());
            return true;
         }
      }
      return false;
   }
};


// s scales the calo / muon pre-scale regions; fishEye is the fish-eye
// distortion strength (the Transform panel slider, 0 = none). The fishEye
// values passed below must match the defaults in FWEventManager.h.
void doFishEyeDistortion(REveProjectionManager* projMgr, float s, float fishEye)
{
    float caloDistortion = 0.05 * s;
    float muonDistortion = 0.025 * s;
    if (projMgr->GetProjection()->GetType() == REveProjection::kPT_RPhi)
    {
        projMgr->GetProjection()->ChangePreScaleEntry(0, 1, caloDistortion);
        projMgr->GetProjection()->ChangePreScaleEntry(0, 2, muonDistortion);
    }
    else
    {
        projMgr->GetProjection()->ChangePreScaleEntry(0, 1, caloDistortion);
        projMgr->GetProjection()->ChangePreScaleEntry(0, 2, muonDistortion);
        projMgr->GetProjection()->ChangePreScaleEntry(1, 1, caloDistortion);
        projMgr->GetProjection()->ChangePreScaleEntry(1, 2, muonDistortion);
    }
    projMgr->UpdateName();

    // static const float s_distortF = 0.001;
      REveProjection* p = projMgr->GetProjection();
    p->SetDistortion(0.005 * fishEye);
    p->SetFixR(310);

    // force an update
    projMgr->ProjectChildren();
}

// Scale with tick labels for a projected view, as in ROOT's
// tutorials/visualisation/eve7/projection_axes.C. The axis goes into its own
// overlay scene, which is drawn in front of the projected geometry. Its ticks
// sit at round values in the original space and follow the projection, so they
// must be rebuilt (UpdateTicks()) whenever the projection changes.
REveProjectionAxis *addProjectionAxis(REveProjectionManager *mng, REveViewer *view, const char *name)
{
   static const char *kAxisFont = "LiberationSerif-Regular"; // ships with ROOT
   static bool fontReady = false;
   if (!fontReady) {
      std::string fontDir = std::string(TROOT::GetDataDir().Data()) + "/fonts/";
      REveText::AssertSdfFont(kAxisFont, fontDir + kAxisFont + ".ttf");
      fontReady = true;
   }

   auto ovl = gEve->SpawnNewScene(Form("%s Axis", name), name);
   ovl->SetIsOverlay(true);

   auto axis = new REveProjectionAxis(mng, Form("%s Axis", name));
   axis->SetFont(kAxisFont);
   axis->SetFontSize(0.022);
   // a fixed grey, legible on both the dark and the light background
   axis->SetUseFgColor(false);
   axis->SetTextColor(kGray + 2);
   axis->SetLineColor(kGray + 2);
   ovl->AddElement(axis);

   view->AddScene(ovl);
   return axis;
}

REveGeoShape* getExtract(const char* extract_name)
{
   std::string file = g_evdBaseDir + "/data/cms_extract.root";
   auto f = TFile::Open(file.c_str());

   TIter next(f->GetListOfKeys());
   TKey *key = nullptr;

   while ((key = (TKey *)next())) {

      TClass *cl = TClass::GetClass(key->GetClassName());

      if (!cl)
         continue;

      if (cl->InheritsFrom("ROOT::Experimental::REveGeoShapeExtract")) {

         if (std::strcmp(key->GetName(), extract_name) == 0)
         {
             auto gse =
                 dynamic_cast<REveGeoShapeExtract *>(key->ReadObj());

             auto gs =
                 REveGeoShape::ImportShapeExtract(gse, 0);
             return gs;
         }
      }
   }

   return nullptr;
}

//==============================================================================
//== init scenes and views  =============================================================
//==============================================================================
void createScenesAndViews(FWProvider *prov)
{
   //view context
   float r = 139.5;
   float z = 290;
   auto prop = new REveTrackPropagator();
   prop->SetMagFieldObj(new REveMagFieldDuo(350, -3.5, 2.0));
   prop->SetMaxR(r);
   prop->SetMaxZ(z);
   prop->SetMaxOrbs(0.5);
   prop->IncRefCount();
   prop->SetDelta(0.5);

   viewContext = new REveViewContext();
   viewContext->SetBarrel(r, z);
   viewContext->SetTrackPropagator(prop);

   // table specs
   auto tableInfo = new REveTableViewInfo();
   prov->SetupTables(tableInfo);

   viewContext->SetTableViewInfo(tableInfo);

     

    auto baseHist = new TH2F("dummy", "dummy", fw3dlego::xbins_n - 1, fw3dlego::xbins, 72, -TMath::Pi(), TMath::Pi());
    caloData = new REveCaloDataHist();
    caloData->AddHistogram(baseHist);
    auto selector = new REveCaloDataSelector();
    caloData->SetSelector(selector);
    gEve->GetWorld()->AddElement(caloData);

   auto calo3d = new REveCalo3D(caloData);
   calo3d->SetBarrelRadius(r);
   calo3d->SetEndCapPos(z);
   calo3d->SetMaxTowerH(300);
   gEve->GetEventScene()->AddElement(calo3d);

   // Geom  ry
   auto b1 = new REveGeoShape("Barrel 1");
   b1->SetShape(new TGeoTube(r -2 , r+2, z));
   b1->SetMainColor(kCyan);

   REveGeoShape* gse = getExtract("VSDGeo3D");
   gEve->GetGlobalScene()->AddElement(gse);
   // Projected RPhi
   if (1)
   {
       auto rPhiEventScene = gEve->SpawnNewScene("RPhi Scene", "RPhiProjected");
       mngRPhi = new REveProjectionManager(REveProjection::kPT_RPhi);

       // distortion
       mngRPhi->GetProjection()->AddPreScaleEntry(0, r - 2, 1.0);
       mngRPhi->GetProjection()->AddPreScaleEntry(0, 300, 0.6);

       mngRPhi->SetImportEmpty(true);
       auto rPhiView = gEve->SpawnNewViewer("RPhi View");
       rPhiView->SetCameraType(REveViewer::kCameraOrthoXOY);
       // 16 matrix elements plus the ortho zoom, as logged by the client camera.
       // Zoom 2.4 frames tracker + calorimeter without fish-eye distortion.
       rPhiView->GetCamera()->SetCamTransMtxStr(
          "1,0,0,0,0,1,0,0,0,0,1,0,775.4515481255246,0,0,1,2.4");
       rPhiView->AddScene(rPhiEventScene);

       auto pgeoScene = gEve->SpawnNewScene("Projection Geometry RPhi");
       // far behind the event: projected jets are drawn at z = -30, tracks and muons at 0
       mngRPhi->SetCurrentDepth(-300);
       mngRPhi->ImportElements(b1, pgeoScene);

       REveStraightLineSet* ls = new REveStraightLineSet("LineSetAxis");
       ls->InitMainTrans();
       ls->AddLine(-700, 0, 0, 700, 0, 0);
       ls->AddLine(0, -700, 0, 0, 700, 0);
       ls->SetMainColor(kBlack);
       mngRPhi->ImportElements(ls, pgeoScene);

       REveGeoShape *gseProj = getExtract("VSDGeoProj");
       mngRPhi->ImportElements(gseProj, pgeoScene);
       rPhiView->AddScene(pgeoScene);
       mngRPhi->SetCurrentDepth(2);
       mngRPhi->ImportElements(calo3d, rPhiEventScene);
       mngRPhi->SetCurrentDepth(0);
       doFishEyeDistortion(mngRPhi, 1, 0);

       axisRPhi = addProjectionAxis(mngRPhi, rPhiView, "RPhi");
   }
   // Projected RhoZ
   if (1)
   {
       auto rhoZEventScene = gEve->SpawnNewScene("RhoZ Scene", "RhoZProjected");
       auto rhoZView = gEve->SpawnNewViewer("RhoZ View");
       rhoZView->SetCameraType(REveViewer::kCameraOrthoXOY);
       // it is working but in the wrong direction
       std::vector<double> v = {1,0,0,0,0,1,0,0,0,0,1,0,1803.8861589595506,0,0,1,3.098029906503475};
       rhoZView->GetCamera()->SetCamTransMtx(v);
       rhoZView->GetCamera()->SetOrthoZoom(1.9); // without fish-eye distortion
       rhoZView->AddScene(rhoZEventScene);



       // rho z event
       mngRhoZ = new REveProjectionManager(REveProjection::kPT_RhoZ);
       mngRhoZ->GetProjection()->AddPreScaleEntry(0, r - 2, 1.0);
       mngRhoZ->GetProjection()->AddPreScaleEntry(1, 310, 1.0);
       mngRhoZ->GetProjection()->AddPreScaleEntry(0, 370, 0.6);
       mngRhoZ->GetProjection()->AddPreScaleEntry(1, 580, 0.4);
       mngRhoZ->SetImportEmpty(true);
       mngRhoZ->SetCurrentDepth(-1);
       mngRhoZ->ImportElements(calo3d, rhoZEventScene);
       mngRhoZ->SetCurrentDepth(0);
       doFishEyeDistortion(mngRhoZ, 0.8, 0);

       // geo rhoz mng
       mngRhoZGeo = new REveProjectionManager(REveProjection::kPT_RhoZ);
       mngRhoZGeo->GetProjection()->AddPreScaleEntry(0, r - 2, 1.0);
       mngRhoZGeo->GetProjection()->AddPreScaleEntry(1, 310, 1.0);
       mngRhoZGeo->GetProjection()->AddPreScaleEntry(0, 370, 0.6);
       mngRhoZGeo->GetProjection()->AddPreScaleEntry(1, 580, 0.4);
       mngRhoZGeo->SetImportEmpty(true);
       auto pgeoScene = gEve->SpawnNewScene("Projection Geometry RhoZ");
       rhoZView->AddScene(pgeoScene);
       // far behind the event, as in RPhi: projected jets and their towers are drawn at z = -30
       mngRhoZGeo->SetCurrentDepth(-300);
       // the barrel stays in the scene, but is not drawn in RhoZ (it can be switched on in the GUI)
       mngRhoZGeo->ImportElements(b1, pgeoScene)->SetRnrSelf(false);
       mngRhoZGeo->ImportElements(getExtract("VSDGeo"), pgeoScene);
       doFishEyeDistortion(mngRhoZGeo, 0.8, 0);

       // Use the geometry manager: it has the same projection as mngRhoZ, but
       // its contents, and so the range of the ticks, do not change per event.
       axisRhoZ = addProjectionAxis(mngRhoZGeo, rhoZView, "RhoZ");
   }
      // collections
   gEve->SpawnNewScene("Collections", "Collections");

   // Table
   if (1) {
      auto tableScene = gEve->SpawnNewScene ("Tables", "Tables");
      auto tableView  = gEve->SpawnNewViewer("Table", "Table View");
      tableView->AddScene(tableScene);
      tableScene->AddElement(viewContext->GetTableViewInfo());
   }

   // Triggers: the names of the triggers that fired in the event, in their own
   // view, not as a collection; not shown at startup, it is in the View menu
   if (prov->HasTriggers()) {
      auto triggerScene  = gEve->SpawnNewScene("Triggers", "Triggers");
      auto triggerViewer = gEve->SpawnNewViewer("Triggers", "Trigger View");
      triggerViewer->SetViewType("TriggerTable");
      triggerViewer->SetMandatory(false);
      triggerViewer->AddScene(triggerScene);
      triggerTable = new FWTriggerTable(prov);
      triggerScene->AddElement(triggerTable);
   }

    //((REveViewer*)(gEve->GetViewers()->FirstChild()))->SetMandatory(false);
}

void evd_run(FWProvider *prov, const std::string &baseDir = ".")
{
   g_evdBaseDir = baseDir;

   auto eveMng = REveManager::Create();
   // no loopback mode, so that clients on other hosts can connect, and no
   // authentication key
   gEve->AllowMultipleRemoteConnections(false, false);

   ROOT::Experimental::gEve->GetWebWindow()->SetClientVersion("15.0");

   std::string locPath = g_evdBaseDir + "/ui5";
   gEve->AddLocation("unidir/", locPath);
   gEve->SetDefaultHtmlPage("file:unidir/eventDisplay.html");

   // printElements(gEve->GetWorld(), true);
   createScenesAndViews(prov);
   // printElements(gEve->GetWorld(), true);

   auto collectionMng = new CollectionManager(prov);
   collectionMng->m_caloData = caloData;
   collectionMng->m_viewContext = viewContext;
   collectionMng->m_mngRPhi = mngRPhi;
   collectionMng->m_mngRhoZ = mngRhoZ;
   collectionMng->m_mngRhoZGeo = mngRhoZGeo;
   collectionMng->m_axisRPhi = axisRPhi;
   collectionMng->m_axisRhoZ = axisRhoZ;

   auto eventMng = new EventManager(collectionMng, prov);
   eventMng->SetTriggerTable(triggerTable);
   TClass::GetClass("EventManager", true);
   gEve->GetWorld()->AddElement(eventMng);

   eventMng->UpdateTitle();
   eventMng->SetName(prov->GetTitle().c_str());

   auto massDialog = new InvMassDialog();
   eventMng->AddElement(massDialog);

   eventMng->InitTriggers();

   auto deviator = std::make_shared<FWSelectionDeviator>();
   gEve->GetSelection()->SetDeviator(deviator);
   gEve->GetHighlight()->SetDeviator(deviator);

   for (auto &spec : prov->GetCollectionSpecs())
   {
      collectionMng->addCollection(spec);
   }

   // The table view shows the first collection, see CollectionManager::addCollection,
   // unless the provider names another one that is there.
   std::string tableColl = prov->GetTableCollection();
   if (!tableColl.empty())
   {
      auto collections = gEve->GetScenes()->FindChild("Collections");
      if (auto coll = collections ? collections->FindChild(tableColl.c_str()) : nullptr)
         viewContext->GetTableViewInfo()->SetDisplayedCollection(coll->GetElementId());
   }

   eventMng->GotoEvent(0);

   // dark mode by default; the Settings popup switches it. eventDisplay.html
   // starts the GUI in the dark theme to match.
   eventMng->setDarkMode(true);

   

   auto defaultViewer = dynamic_cast<REveViewer *>(gEve->GetViewers()->FirstChild());
   defaultViewer->SetName("3D View");
   defaultViewer->SetAxesColor(kGray + 2);
   // 16 matrix elements plus the ortho zoom, as logged by the client camera
   defaultViewer->GetCamera()->SetCamTransMtxStr(
      "0.5959113929618195,-0.8004479141104681,0.06459681520399758,0,"
      "0.802123192755044,0.5971585917027858,0,0,"
      "-0.03857454319570427,0.05181460365323833,0.9979114447011297,0,"
      "275.447406312539,-413.7404815474096,35.79954893399402,1,"
      "1");

   // Window layout at startup, 2x2: the 3D and RPhi views on top, the RhoZ view
   // and the table at the bottom. Views can be rearranged by dragging them by
   // their toolbars.
   auto findViewer = [](const char *name) { return dynamic_cast<REveViewer *>(gEve->GetViewers()->FindChild(name)); };
   auto mainPack = gEve->GetWindowManager()->GetMainPack();
   mainPack->SetVertical();
   auto top = mainPack->NewHorizontalPack();
   top->AddViewer(defaultViewer);
   if (auto v = findViewer("RPhi View"))
      top->AddViewer(v);
   auto bottom = mainPack->NewHorizontalPack();
   for (const char *name : {"RhoZ View", "Table"})
   {
      if (auto v = findViewer(name))
         bottom->AddViewer(v);
   }
   // a list of names: narrower than the other views
   if (auto v = findViewer("Triggers"))
      bottom->AddViewer(v, 0.5);

   gEnv->SetValue("WebEve.DisableShow", 1);
   gEve->Show();
}
