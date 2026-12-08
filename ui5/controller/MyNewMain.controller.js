sap.ui.define(['rootui5/eve7/controller/Main.controller',
               'rootui5/eve7/lib/EveManager',
               "sap/ui/core/mvc/XMLView",
               'sap/ui/core/Fragment',
               'sap/m/MenuItem',
               'sap/m/CheckBox',
               'rootui5/eve7/lib/GlViewerRCore',
               'rootui5/eve7/controller/EveTable.controller'
], function(MainController, EveManager, XMLView, Fragment, MenuItem, CheckBox, GlViewerRCore, EveTableController) {
   "use strict";

   // Cell text colours of the Table view in a dark theme; ROOT's eve.css sets
   // black and light gray, for a light background.
   const kDarkTableCss = `
.vsdTableCellPassDark { color: #e8e8e8; }
.vsdTableCellFailDark { color: #7d7d7d; }
`;

   // Check boxes of the trigger filter popover; only those fired in the data are shown.
   const kTypicalTriggers = [
      "HLT_Dimuon0_Jpsi", "HLT_DoubleMu4_3_Jpsi", "HLT_DoubleMu4_Jpsi_Displaced", "HLT_Mu7p5_L2Mu2_Jpsi",
      "HLT_DoubleMu4_3_LowMass", "HLT_Dimuon0_Upsilon_NoVertexing", "HLT_IsoMu24", "HLT_Mu50",
      "HLT_Ele32_WPTight_Gsf", "HLT_DoubleEle25_CaloIdL_MW", "HLT_Photon200",
      "HLT_PFJet500", "HLT_PFHT1050", "HLT_PFMET120_PFMHT120_IDTight",
      "L1_SingleMu22", "L1_SingleMu7", "L1_DoubleMu0_SQ", "L1_DoubleMu0er1p5_SQ_OS_dR_Max1p4"
   ];

   return MainController.extend("custom.MyNewMain", {

      onWebsocketClosed : function() {
         var elem = this.byId("centerTitle");
         elem.setHtmlText("<strong style=\"color: red;\">Client Disconnected !</strong>");
      },

      onInit: function() {
         console.log('MAIN CONTROLLER INIT 2');
         MainController.prototype.onInit.apply(this, arguments);
         this.mgr.handle.setReceiver(this);
         //this.mgr.
         console.log("register my controller for init");
         
         var elem = this.byId("centerTitle");
         let title = "<strong>" + elem.getProperty("htmlText")+ "</strong>";

let pthis = this;
         this.mgr.UT_refresh_invmass_dialog = function () {
            pthis.invMassDialogRefresh();
         }
         // EventManager changed (event, filter); before onEveManagerInit there is no fw2gui yet.
         // Called while the scene changes are imported: an exception here would stop
         // their import, and the server waits for the client before it sends more.
         this.mgr.UT_refresh_event_info = function () {
            if (!pthis.fw2gui) return;
            try {
               pthis.showEventInfo();
            } catch (e) {
               console.error("showEventInfo failed:", e);
            }
         }
          
         elem.setHtmlText(title);

         // GL viewers take RQ_LineScale and RQ_MarkerScale from the URL (default 1) and apply
         // them in bootstrap(); without a URL value, use the input's current value instead (also
         // for views opened later); an explicit URL value wins and is shown in the input
         let urlParams = new URLSearchParams(window.location.search);
         let url_line = urlParams.get("RQ_LineScale");
         let url_marker = urlParams.get("RQ_MarkerScale");
         if (url_line) this.byId("lineScaleInput").setValue(url_line);
         if (url_marker) this.byId("markerScaleInput").setValue(url_marker);
         if (!url_line || !url_marker) {
            let orig_bootstrap = GlViewerRCore.prototype.bootstrap;
            GlViewerRCore.prototype.bootstrap = function () {
               if (!url_line)
                  this.RQ_LineScale = parseFloat(pthis.byId("lineScaleInput").getValue()) || 1;
               if (!url_marker)
                  this.RQ_MarkerScale = parseFloat(pthis.byId("markerScaleInput").getValue()) || 1;
               return orig_bootstrap.apply(this, arguments);
            };
         }
      },

      onEveManagerInit: function() {

         MainController.prototype.onEveManagerInit.apply(this, arguments);
         var world = this.mgr.childs[0].childs;

         // this is a prediction that the fireworks GUI is the last element after scenes
         // could loop all the elements in top level and check for typename
         var last = world.length -1;

         if (world[last]._typename == "EventManager") {
            this.fw2gui = (world[last]);
            this.hookFileName();
            this.showEventInfo();
         }
      },

      // Refit the file name whenever it, the event counter next to it, or the
      // window changes size.
      hookFileName: function() {
         if (this.fileNameHooked) return;
         this.fileNameHooked = true;
         let refit = () => this.fitFileName();
         this.byId("fileName").addEventDelegate({ onAfterRendering: refit });
         this.byId("fileNav").addEventDelegate({ onAfterRendering: refit });
         // the filter info widens GoToEvent's group when it shows
         this.byId("triggerFilterInfo").addEventDelegate({ onAfterRendering: refit });
         window.addEventListener("resize", refit);
      },

      // Show the data file name in the room between GoToEvent and the event
      // counter. A path too long for it is trimmed at the start ("…/dir/file.root"),
      // so that it does not run under GoToEvent; the tooltip has the full name.
      fitFileName: function() {
         let full = this.fullFileName;
         let label = this.byId("fileName");
         if (!full || !label) return;
         label.setTooltip(full);

         let ld = label.getDomRef(), nd = this.byId("fileNav").getDomRef(), bar = this.byId("otb2").getDomRef();
         let mid = bar && bar.querySelector(".sapMBarPH");
         if (!ld || !nd || !mid) {
            if (label.getText() !== full) label.setText(full);
            return;
         }
         // Measure from where GoToEvent sits when centered: the Bar pushes its
         // middle content aside when the right side is too wide, and measuring
         // from its current place would let the name keep it there.
         let br = bar.getBoundingClientRect();
         let midRight = br.left + br.width / 2 + mid.getBoundingClientRect().width / 2;
         let navLeft = nd.getBoundingClientRect().left;
         let labelGap = Math.max(0, navLeft - ld.getBoundingClientRect().right); // margin before the counter
         let room = navLeft - labelGap - midRight - 24;                           // 24px clear of GoToEvent

         let ctx = this.measureCtx || (this.measureCtx = document.createElement("canvas").getContext("2d"));
         ctx.font = getComputedStyle(ld).font;
         let fits = t => ctx.measureText(t).width <= room;

         let text = full;
         if (!fits(text)) {
            let i = 1;
            while (i < full.length - 1 && !fits("\u2026" + full.substring(i))) ++i;
            text = "\u2026" + full.substring(i);
         }
         if (label.getText() !== text) label.setText(text);
      },

      showFWLog: function () {
            let idx = this.fw2gui.childs.length -1;
            sap.m.URLHelper.redirect(this.fw2gui.childs[idx].fTitle, true);
      },
      onWebsocketMsg : function(handle, msg, offset)
      {
         this.mgr.onWebsocketMsg(handle, msg, offset);
      },


      sceneElementChange: function(msg) {
         console.log("ddddddxxxxx sceneElementChange", msg)
      },

      showHelp : function(oEvent) {
         alert("=====User support: dummy@cern.ch");
      },

      eventFilterShow: function () {
         if (this.eventFilter){
            this.eventFilter.openFilterDialog();
         }
         else {
            let pthis = this;
            XMLView.create({
               viewName: "custom.view.EventFilter",
            }).then(function (oView) {
               pthis.eventFilter = oView.getController();
               pthis.eventFilter.setManager(pthis.mgr);
               pthis.eventFilter.setGUIElement(pthis.fw2gui);
              // console.log(oView, "filter dialog", oView.byId("filterDialog"));
               pthis.eventFilter.makeTables();
               pthis.eventFilter.openFilterDialog();
            }).catch(function (e) {
               console.error("Failed to open filter dialog:", e);
            });
         }
      },
      showEventInfo : function() {
         // console.log("showEventInfo");
         let ei = this.fw2gui.fTitle.split("/");
         var event = ei[0];
         var nevents = ei[1];
         var run = ei[2];
         var lumi = ei[3];
         let eiei = ei[4];
         document.title = this.fw2gui.fName +": " + event + "/" + nevents;

         this.byId("runInput").setValue(run);
         this.byId("lumiInput").setValue(lumi);
         this.byId("eventInput").setValue(eiei);

         this.fullFileName = this.fw2gui.fName;
         this.byId("fileName").setDesign("Bold");
         this.fitFileName();


         this.byId("fileNav").setText(event + "/" + nevents);
         this.byId("fileNav").setDesign("Bold");

         this.byId("projections").setValue(this.fw2gui.planeAngle);

         this.byId("gotoEventInput").setValue(event);

         // An exception in onEveManagerInit, which calls this, would also keep the
         // Summary from registering for scene changes.
         try {
            this.showTriggerFilter(parseInt(event), parseInt(nevents));
         } catch (e) {
            console.error("showTriggerFilter failed:", e);
         }

         this.applyDarkMode(!!this.fw2gui.darkMode);
      },

      /** Trigger filter state, kept on the server (EventManager::setTriggerFilter). */
      showTriggerFilter: function(event, nevents) {
         let gui = this.fw2gui;
         let btn = this.byId("triggerFilterBtn");
         let info = this.byId("triggerFilterInfo");

         if (!gui.hasTriggers) {
            btn.setEnabled(false).setTooltip("No trigger results (Triggers branch) in this file");
            info.setVisible(false);
            return;
         }
         btn.setEnabled(true).setTooltip("Only show events that pass a trigger filter");

         if (!this.triggerNames) {
            let list = gui.childs.find(c => c.fName == "TriggerList");
            this.triggerNames = list ? JSON.parse(list.fTitle).sort() : [];
            this.makeTypicalTriggerBoxes();
         }

         let active = gui.filterEnabled && gui.filterExpr && !gui.filterError;
         btn.setType(active ? "Emphasized" : "Default");

         // e.g. "Event 52/100 · Passed 27/53"; the place among the passing events
         // counts from 1, a current event that does not pass shows as "–"
         if (active) {
            let passed = gui.filterPassed
               ? "Passed " + (gui.filterPos || "–") + "/" + gui.filterPassed
               : "No event passes";
            info.setText("Event " + event + "/" + nevents + " · " + passed);
         }
         info.setVisible(!!active);

         this.byId("triggerFilterEnable").setState(gui.filterEnabled);
         // only when the server's expression changed, so that typing is not overwritten
         if (gui.filterExpr !== this.shownFilterExpr) {
            this.shownFilterExpr = gui.filterExpr;
            this.setTriggerFilterControls(gui.filterExpr);
         }

         // the check boxes are valid names, so an error is in the typed expression
         let input = this.byId("triggerFilterInput");
         if (gui.filterError) {
            input.setValueState("Error").setValueStateText(gui.filterError);
         } else if (input.getValueState() == "Error" && !this.badFilterChars) {
            input.setValueState("None");
         }

         let count = this.byId("triggerFilterCount");
         if (active) {
            count.setText(gui.filterPassed ? gui.filterPassed + "/" + nevents + " events pass" : "No event passes");
            count.setState(gui.filterPassed ? "None" : "Error");
         } else {
            count.setText("");
         }
      },

      /** One check box per typical trigger fired in the data. */
      makeTypicalTriggerBoxes: function() {
         let box = this.byId("typicalTriggerBox");
         let present = new Set(this.triggerNames);
         this.typicalTriggerBoxes = [];
         for (let name of kTypicalTriggers) {
            if (!present.has(name)) continue;
            let cb = new CheckBox({ text: name, select: this.onTriggerFilterChange.bind(this) });
            box.addItem(cb);
            this.typicalTriggerBoxes.push(cb);
         }
         if (!this.typicalTriggerBoxes.length)
            box.addItem(new sap.m.Text({ text: "None of them is in this file" }));
      },

      /** Splits the server's expression into the check boxes and the typed rest. */
      setTriggerFilterControls: function(expr) {
         let terms = expr ? expr.split("||").map(t => t.trim()) : [];
         let checked = new Set();
         for (let cb of this.typicalTriggerBoxes) {
            let on = terms.includes(cb.getText());
            cb.setSelected(on);
            if (on) checked.add(cb.getText());
         }
         this.byId("triggerFilterInput").setValue(terms.filter(t => !checked.has(t)).join(" || "));
      },

      onPressTriggerFilter: function(oEvent) {
         this.byId("triggerFilterPopover").openBy(oEvent.getSource());
      },

      /** The checked triggers and the typed expression, joined with ||. */
      onTriggerFilterChange: function(oEvent) {
         let input = this.byId("triggerFilterInput"), enable = this.byId("triggerFilterEnable");
         let typed = input.getValue().trim();

         // only these characters, so that the expression can go into the MIR string as it is
         this.badFilterChars = /[^A-Za-z0-9_*?|& ]/.test(typed);
         if (this.badFilterChars) {
            input.setValueState("Error").setValueStateText("Use only trigger names, * ? wildcards, || and &&");
            return;
         }
         input.setValueState("None");

         let terms = this.typicalTriggerBoxes.filter(cb => cb.getSelected()).map(cb => cb.getText());
         if (typed) terms.push(typed);
         let expr = terms.join(" || ");

         // choosing triggers switches the filter on
         if (oEvent.getSource() !== enable && expr)
            enable.setState(true);

         this.sendTriggerFilter(expr, enable.getState());
      },

      onTriggerFilterClear: function() {
         this.typicalTriggerBoxes.forEach(cb => cb.setSelected(false));
         this.byId("triggerFilterInput").setValue("").setValueState("None");
         this.badFilterChars = false;
         this.sendTriggerFilter("", false);
      },

      sendTriggerFilter: function(expr, enabled) {
         this.mgr.SendMIR("setTriggerFilter(\"" + expr + "\", " + enabled + ")",
                          this.fw2gui.fElementId, "EventManager");
      },

      /** Suggest names for the last pattern of the expression, the part after its last || or &&. */
      onTriggerFilterSuggest: function(oEvent) {
         let input = oEvent.getSource();
         let value = oEvent.getParameter("suggestValue") || "";
         // the typed text; while moving through the list, the field shows the focused name instead
         this.suggestedFilterValue = value;
         let word = value.split(/\|\||&&/).pop().trim();

         input.destroySuggestionItems();
         if (!word || !this.triggerNames) return;

         // the pattern anywhere in the name, ignoring case
         let re;
         try {
            re = new RegExp(word.replace(/[.+^${}()|[\]\\]/g, "\\$&").replace(/\*/g, ".*").replace(/\?/g, "."), "i");
         } catch (e) {
            return;
         }
         let n = 0;
         for (let name of this.triggerNames) {
            if (!re.test(name)) continue;
            input.addSuggestionItem(new sap.ui.core.Item({ text: name }));
            if (++n == 50) break;
         }
      },

      /** Put the chosen name in place of the last pattern, keeping the rest of the expression. */
      onTriggerFilterSuggestionSelected: function(oEvent) {
         let item = oEvent.getParameter("selectedItem");
         if (!item) return;
         // setting the value here makes the Input keep it instead of the item text
         let m = (this.suggestedFilterValue || "").match(/^(.*(\|\||&&))/);
         oEvent.getSource().setValue(m ? m[1] + " " + item.getText() : item.getText());
      },

      /** Dark mode is kept on the server (EventManager::setDarkMode), which also
        * gives the GL viewers a black background; here the GUI follows with a
        * dark UI5 theme, as FireworksWeb does. */
      onDarkModeChange: function(oEvent) {
         this.mgr.SendMIR("setDarkMode(" + oEvent.getParameter("state") + ")", this.fw2gui.fElementId, "EventManager");
      },

      applyDarkMode: function(dark) {
         this.byId("darkModeSwitch").setState(dark);
         if (this.themeIsDark === dark)
            return;

         if (this.lightThemeName === undefined) {
            // light and dark variant of the theme the page started with
            // (eventDisplay.html starts in sap_fiori_3_dark)
            let theme = sap.ui.getCore().getConfiguration().getTheme();
            this.lightThemeName = theme.replace(/_dark$/, "");
            this.darkThemeName = this.lightThemeName + "_dark";
            this.themeIsDark = theme.endsWith("_dark");
            this.setupDarkTableCells();
            if (this.themeIsDark === dark)
               return;
         }
         this.themeIsDark = dark;
         sap.ui.getCore().applyTheme(dark ? this.darkThemeName : this.lightThemeName);
      },

      /** The Table view writes its cells with fixed light-theme colours: use other
        * classes in the dark theme, and redraw the tables when the theme changes. */
      setupDarkTableCells: function() {
         let style = document.createElement("style");
         style.textContent = kDarkTableCss;
         document.head.appendChild(style);

         let pthis = this;
         let origGetCellText = EveTableController.prototype.getCellText;
         EveTableController.prototype.getCellText = function(value, filtered) {
            if (!pthis.themeIsDark)
               return origGetCellText.apply(this, arguments);
            return "<span class='" + (filtered ? "vsdTableCellPassDark" : "vsdTableCellFailDark") + "'>" + value + "</span>";
         };

         sap.ui.getCore().attachThemeChanged(this.refreshTables.bind(this));
         // tables built before getCellText was replaced, e.g. when the page starts dark
         this.refreshTables();
      },

      /** The viewer types of this display on top of ROOT's: "TriggerTable" is
       *  the list of fired triggers (FWTriggerTable.h). */
      getViewerType: function(elem) {
         if (elem.ViewType === "TriggerTable")
            return { view: "custom.view.TriggerTable", route: "TriggerTable" };
         return MainController.prototype.getViewerType.apply(this, arguments);
      },

      /** Rebuild the Table views, so that their cells use the current getCellText. */
      refreshTables: function() {
         this.mgr.FindViewers().forEach(function(viewer) {
            if (viewer.ca && viewer.ca._controllerName == "rootui5.eve7.controller.EveTable") {
               let ctrl = viewer.ca.getController();
               ctrl.refreshTable = true;
               ctrl.bindTableColumns = true;
               ctrl.endChanges();
            }
         });
      },

      nextEvent : function(oEvent) {
          this.mgr.SendMIR("NextEvent()", this.fw2gui.fElementId, "EventManager");
      },

      prevEvent : function(oEvent) {
         this.mgr.SendMIR("PreviousEvent()", this.fw2gui.fElementId, "EventManager");
      },

      gotoEvent : function(id) {
         let nevents = parseInt(this.fw2gui.fTitle.split("/")[1]);

         if (isNaN(id)) id = 0;
         id = Math.max(0, Math.min(id, nevents - 1));

         // show the clamped value
         this.byId("gotoEventInput").setValue(id);

         this.mgr.SendMIR("GotoEvent(" + id + ")", this.fw2gui.fElementId, "EventManager");
      },

      onGotoEventSubmit : function(oEvent) {
         this.gotoEvent(parseInt(oEvent.getParameter("value")));
      },

      toggleGedEditor: function() {
         this.byId("Summary").getController().toggleEditor();
      },

      onPressSettings: function(oEvent)
      {
         this.byId("settingsPopover").openBy(oEvent.getSource());
      },

      onPressInvMass: function(oEvent)
      {
			var oButton = oEvent.getSource(),
			oView = this.getView();
            let pthis = this;
			// create popover
			if (!this._pPopover) {
				this._pPopover = Fragment.load({
					id: oView.getId(),
					name: "custom.view.InvMassPopover",
					controller: this
            }).then(function (oPopover) {
               oView.addDependent(oPopover);
					return oPopover;
				});
			}
			this._pPopover.then(function(oPopover) {
            pthis.fw2gui.childs[0].w = oPopover;

            let cl = oPopover.getContent();
            cl[0].setHtmlText("<pre>Press \'Calculate\' button to get result \nof current selection state</pre>");
				oPopover.openBy(oButton);
			});
      },
      handleInvMassCalcPress : function()
      {
		//	this.byId("myPopover").close();

         let inmd =  this.fw2gui.childs[0];
         this.mgr.SendMIR("Calculate()", inmd.fElementId, "InvMassDialog");
      },

      invMassDialogRefresh : function()
      {
         if (this.fw2gui) {
            let inmd = this.fw2gui.childs[0];
            if (inmd.w) {
               let cl = inmd.w.getContent();
               cl[0].setHtmlText(inmd.fTitle);
            }
         }
      },

      autoplay: function (oEvent) {
         console.log("AUTO", oEvent.getParameter("selected"));
         this.mgr.SendMIR("autoplay(" + oEvent.getParameter("selected") + ")", this.fw2gui.fElementId, "EventManager");
      },

      playdelay: function (oEvent) {
         console.log("playdelay ", oEvent.getParameter("value"));
         let pd_milisec = oEvent.getParameter("value") * 1000;
         this.mgr.SendMIR("playdelay(" + pd_milisec + ")", this.fw2gui.fElementId, "EventManager");
      },

      // Set a GL viewer factor, "RQ_LineScale" or "RQ_MarkerScale", in all GL views.
      setPointLineScale: function (name, scale) {
         for (let ctrl of this.mgr.gl_controllers) {
            let v = ctrl.viewer;
            if (!v?.creator || v.RQ_Mode == "Direct") continue;   // Direct mode never sets the factors
            v[name] = scale;
            v.creator.SetupPointLineFacs(v.RQ_SSAA,
                                         v.RQ_MarkerScale * v.canvas.pixelRatio,
                                         v.RQ_LineScale   * v.canvas.pixelRatio);
         }
         // rebuild the current event so its tracks and markers pick up the new size
         this.mgr.SendMIR("GotoEvent(" + this.byId("gotoEventInput").getValue() + ")",
                          this.fw2gui.fElementId, "EventManager");
      },

      setLineScale: function (scale) {
         this.setPointLineScale("RQ_LineScale", scale);
      },

      onLineScaleChange: function (oEvent) {
         let s = parseFloat(oEvent.getParameter("value"));
         if (s > 0) this.setLineScale(s);
      },

      setMarkerScale: function (scale) {
         this.setPointLineScale("RQ_MarkerScale", scale);
      },

      onMarkerScaleChange: function (oEvent) {
         let s = parseFloat(oEvent.getParameter("value"));
         if (s > 0) this.setMarkerScale(s);
      },

      /*   onProjectionSubmit: function (oEvent) {
            var nValue = Number(oEvent.getParameter("value"));
   
            if (isNaN(nValue) || nValue < -180 || nValue > 180) {
               sap.m.MessageToast.show(
                  "Projection angle must be between -180 and 180."
               );
               return;
            }
   
            this.mgr.SendMIR(
               "setPlaneRotation(" + nValue + ", true)",
               this.fw2gui.fElementId,
               "EventManager"
            );
         }
         */onProjectionStepUp: function () {
   const oInput = this.byId("projections");
   let value = parseFloat(oInput.getValue());

   if (isNaN(value))
      value = 0;

   value += 1;

   if (value > 180)
      value = 180;

   value = Math.round(value * 100) / 100;

   oInput.setValue(value);
   this.onProjectionSubmit();
},

onProjectionStepDown: function () {
   const oInput = this.byId("projections");
   let value = parseFloat(oInput.getValue());

   if (isNaN(value))
      value = 0;

   value -= 1;

   if (value < -180)
      value = -180;

   value = Math.round(value * 100) / 100;

   oInput.setValue(value);
   this.onProjectionSubmit();
},

onProjectionSubmit: function (oEvent) {
   const oInput = this.byId("projections");
   let value = parseFloat(oInput.getValue());

   if (isNaN(value)) {
      oInput.setValue(0);
      return;
   }

   value = Math.round(value * 100) / 100;

   console.log("Projection:", value);

   this.mgr.SendMIR(
      "setPlaneRotation(" + value + ", true)",
      this.fw2gui.fElementId,
      "EventManager"
   );
}

   });
});
