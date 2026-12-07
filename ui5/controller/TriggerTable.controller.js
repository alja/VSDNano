sap.ui.define([
   'sap/ui/core/mvc/Controller',
   'sap/ui/model/json/JSONModel',
   'sap/ui/model/Filter',
   'sap/ui/model/FilterOperator',
   'sap/ui/core/UIComponent',
   'rootui5/eve7/lib/EveManager'
], function (Controller, JSONModel, Filter, FilterOperator, UIComponent, EveManager) {

   "use strict";

   // Triggers that fired in the current event, one row per trigger. The rows
   // come from the FWTriggerTable element (FWTriggerTable.h), the only element
   // of the viewer's scene; the server rewrites its fFired list on every event
   // change. Its viewer has the view type "TriggerTable", which MyNewMain maps
   // to this view.
   return Controller.extend("custom.controller.TriggerTable", {

      onInit: function () {
         this.model = new JSONModel({ rows: [] });
         this.getView().setModel(this.model);

         let data = this.getView().getViewData();
         if (data) {
            this.setupManagerAndViewType(data.eveViewerId, data.mgr);
         } else {
            UIComponent.getRouterFor(this).getRoute("TriggerTable")
               .attachPatternMatched(this.onViewObjectMatched, this);
         }
      },

      onViewObjectMatched: function (oEvent) {
         let args = oEvent.getParameter("arguments");
         // As in ROOT's table views: switchSingle() passes the manager in
         // EVE.$eve7tmp; without it take it from the main page, or go there.
         let moredata = EVE.$eve7tmp || EveManager.FindMainPageViewer(this.getView(), args.viewName);
         delete EVE.$eve7tmp;
         if (!moredata) {
            UIComponent.getRouterFor(this).navTo("Default", {}, true);
            return;
         }
         this.setupManagerAndViewType(moredata.eveViewerId, moredata.mgr);
         this.mgr.controllers[0].setToolbarExpandedAction(this);
      },

      setupManagerAndViewType: function (eveViewerId, mgr) {
         this.eveViewerId = eveViewerId;
         this.mgr = mgr;

         let viewer = this.mgr.GetElement(this.eveViewerId);
         this.byId("titleLabel").setText(viewer.fName);

         this.sceneId = viewer.childs[0].fSceneId;
         // endChanges() is called after every change to the scene
         this.mgr.RegisterSceneReceiver(this.sceneId, this);

         this.fillTable();
      },

      /** The FWTriggerTable element; looked up each time, the scene's children
       *  can be replaced when it is streamed again. */
      triggerElement: function () {
         let scene = this.mgr.GetElement(this.sceneId);
         return scene && scene.childs ? scene.childs[0] : null;
      },

      fillTable: function () {
         let el = this.triggerElement(),
             fired = (el && el.fFired) || [];

         // Level is the name up to the first '_': HLT or L1 for NanoAOD. Sorting
         // by name puts HLT_ before L1_.
         let rows = fired.map(name => {
            let i = name.indexOf('_');
            return { level: i > 0 ? name.substring(0, i) : "", name: name };
         }).sort((a, b) => a.name < b.name ? -1 : a.name > b.name ? 1 : 0);
         this.model.setData({ rows: rows });

         let counts = {};
         for (let r of rows)
            counts[r.level] = (counts[r.level] || 0) + 1;
         let parts = Object.keys(counts).sort().map(k => `${k || "other"} ${counts[k]}`);
         this.byId("summaryLabel").setText(rows.length ? `${rows.length} fired (${parts.join(", ")})` : "none fired");

         this.applyFilter();
      },

      endChanges: function () {
         this.fillTable();
      },

      onFilterChange: function (oEvent) {
         this.filterText = oEvent.getParameter("newValue");
         this.applyFilter();
      },

      /** Keeps the name filter across events. */
      applyFilter: function () {
         let binding = this.byId("triggerTable").getBinding("rows");
         if (!binding) return;
         let text = this.filterText || "";
         binding.filter(text ? [new Filter({ path: "name", operator: FilterOperator.Contains, value1: text, caseSensitive: false })] : []);
      },

      onExit: function () {
         if (this.mgr && this.sceneId)
            this.mgr.UnRegisterSceneReceiver(this.sceneId, this);
      },

      switchSingle: function () {
         EVE.$eve7tmp = { mgr: this.mgr, eveViewerId: this.eveViewerId };
         UIComponent.getRouterFor(this).navTo("TriggerTable",
            { viewName: this.mgr.GetElement(this.eveViewerId).fName });
      },

      detachViewer: function () {
         this.mgr.controllers[0].removeView(this.mgr.GetElement(this.eveViewerId));
         this.destroy();
      }
   });
});
