// options.as - PC SETTINGS in the game's Settings screen (lobby.Options: lobby and pause).
//
// The stock screen: categories on the left (CONTROLS / GAMEPLAY / AUDIO), the focused
// category's options on the right, filled by native through SetOptionsInfo. PC SETTINGS is
// added as the last category; its entries open the PC screen in the same look:
// DISPLAY / GRAPHICS / CONTROLS / KEY BINDINGS / GAME on the left, their rows on the right
// (options_rows.as). Rows are the launcher's (native session); nothing is written before
// APPLY (Y, or the question when leaving with changes).
var fuseOptions = _global.lobby.Options.prototype;
if (fuseOptions != undefined && fuseOptions.fuseStockSetOptionsInfo == undefined)
{
   fuseOptions.fusePages = ["Display","Graphics","Controls","Bindings","Game"];
   fuseOptions.fuseTitles = ["DISPLAY","GRAPHICS","CONTROLS","KEY BINDINGS","GAME"];

   fuseOptions.fuseStockSetOptionsInfo = fuseOptions.SetOptionsInfo;
   fuseOptions.fuseStockShowOptionsCategory = fuseOptions.ShowOptionsCategory;
   fuseOptions.fuseStockSelect = fuseOptions.Select;
   fuseOptions.fuseStockBack = fuseOptions.Back;
   fuseOptions.fuseStockChangeSelection = fuseOptions.ChangeSelection;
   fuseOptions.fuseStockUpdateButtonHints = fuseOptions.UpdateButtonHints;
   fuseOptions.fuseStockSquare = fuseOptions.Square;
   fuseOptions.fuseStockTriangle = fuseOptions.Triangle;
   fuseOptions.fuseStockStart = fuseOptions.Start;
   fuseOptions.fuseStockTab = fuseOptions.Tab;
   fuseOptions.fuseStockOutro = fuseOptions.Outro;

   // Native refreshes the stock options with this after each change. While the PC screen is
   // open the call is kept for when it closes.
   fuseOptions.SetOptionsInfo = function(options, values, types, enums)
   {
      if (this.fusePc)
      {
         this.fuseStockInfo = [options,values,types,enums];
         return;
      }
      this.fuseStockSetOptionsInfo(options,values,types,enums);
      this.fuseAddEntry();
   };

   fuseOptions.fuseAddEntry = function()
   {
      var categories = this.left_menu.category_options;
      var links = [];
      var templates = [];
      for (var index = 0; index < this.fusePages.length; index++)
      {
         links.push({enum:-1,type:this.OPTION_MENU_LINK,name:this.fuseTitles[index],value:0,fusePage:index});
         templates.push(this.GetTemplateFromType(this.OPTION_MENU_LINK));
      }
      this.fuseEntry = this.optionArrays.length;
      this.optionArrays.push(links);
      this.templateArrays.push(templates);
      categories.Refresh(categories.listArray.concat([["PC SETTINGS"]]),true);
      if (this.fuseReturnTo != undefined)
      {
         categories.Set(this.fuseReturnTo);
         categories.Update();
         delete this.fuseReturnTo;
      }
      this.prevCategory = -1;
      this.ShowOptionsCategory(categories._I);
   };

   fuseOptions.ShowOptionsCategory = function(index)
   {
      if (this.fusePc)
      {
         this.fuseShowPage(index);
         return;
      }
      this.right_menu.options.fuseTemplates = undefined;
      this.right_menu.options.fuseSlots = undefined;
      this.fuseStockShowOptionsCategory(index);
      if (index != this.fuseEntry)
      {
         this.fuseHelp("");
         return;
      }
      var available = _global.fusePc("available") == true;
      this.fuseDim(this.right_menu.options,available);
      this.fuseHelp(available ? "Display, graphics, controls and game settings of the PC version." :
                    String(_global.fusePc("status")));
   };

   fuseOptions.Select = function()
   {
      if (this.fusePc)
      {
         this.fuseSelect();
         return;
      }
      var option = this.right_menu.options.CurrentOption;
      if (this.currentList == this.options && option.data.fusePage != undefined)
         this.fuseOpen(option.data.fusePage);
      else
         this.fuseStockSelect();
   };

   fuseOptions.fuseOpen = function(page)
   {
      if (_global.fusePc("open",_global.isLobby ? "lobby" : "paused") != true)
      {
         flash.external.ExternalInterface.call("playSound","MenuErrorEvent");
         this.fuseHelp(String(_global.fusePc("status")));
         return;
      }
      var categories = this.categories;
      this.fuseStock = {options:this.optionArrays,templates:this.templateArrays,
                        names:categories.listArray,index:categories._I};
      delete this.fuseStockInfo;
      this.fusePc = true;
      this.fuseMode = "rows";
      this.left_menu.header.SetHeader("FUSE","/ PC SETTINGS",500);
      this.right_menu.header.tab_bar._visible = false;
      var names = [];
      for (var index = 0; index < this.fuseTitles.length; index++)
         names.push([this.fuseTitles[index]]);
      categories.Refresh(names,true);
      categories.Set(page);
      categories.Update();
      this.prevCategory = -1;
      this.ShowOptionsCategory(page);
      flash.external.ExternalInterface.call("playSound","MenuEnterEvent");
   };

   fuseOptions.fuseClose = function()
   {
      var stock = this.fuseStock;
      this.fuseFocusLeft();
      this.fusePc = false;
      delete this.fuseMode;
      delete this.fuseStock;
      this.left_menu.header.SetHeader("FUSE","/ " + _global.g.Loc.Localize("LOBBY_SETTINGS"),500);
      this.right_menu.header.tab_bar._visible = true;
      this.optionArrays = stock.options;
      this.templateArrays = stock.templates;
      this.categories.Refresh(stock.names,true);
      this.categories.Set(stock.index);
      this.categories.Update();
      this.prevCategory = -1;
      var info = this.fuseStockInfo;
      delete this.fuseStockInfo;
      if (info != undefined)
      {
         this.fuseReturnTo = stock.index;
         this.SetOptionsInfo(info[0],info[1],info[2],info[3]);
      }
      else
         this.ShowOptionsCategory(stock.index);
      this.UpdateButtonHints();
      flash.external.ExternalInterface.call("playSound","MenuBackEvent");
   };

   fuseOptions.fuseFocusLeft = function()
   {
      if (this.currentList != this.categories)
         this.FocusLeftSide();
   };

   fuseOptions.Back = function()
   {
      if (!this.fusePc)
      {
         this.fuseStockBack();
         return;
      }
      if (this.fuseMode == "capture")
         this.fuseEndCapture(true);
      else if (this.fuseMode == "confirm")
         this.fuseLeaveConfirm();
      else if (this.currentList == this.options)
      {
         this.FocusLeftSide();
         this.UpdateButtonHints();
         this.fuseShowHelp();
      }
      else if (_global.fusePc("dirty") == true)
         this.fuseShowConfirm();
      else
         this.fuseClose();
   };

   fuseOptions.ChangeSelection = function(x, y)
   {
      if (!this.fusePc)
      {
         this.fuseStockChangeSelection(x,y);
         return;
      }
      if (this.fuseMode == "capture")
         return;
      var list = this.right_menu.options;
      if (this.currentList == this.categories)
      {
         // Up / down: the page, right: its rows (stock).
         this.fuseStockChangeSelection(x,y);
         this.fuseShowHelp();
         return;
      }
      var row = this.fuseMode == "rows" ? this.fuseRows[list._I] : undefined;
      if (x != 0 && row.enabled && row.kind != "b" && row.kind != "a")
      {
         this.fuseMove(list._I,x > 0 ? 1 : -1);
         return;
      }
      if (x < 0 && this.fuseMode == "rows")
      {
         this.FocusLeftSide();
         this.UpdateButtonHints();
         this.fuseShowHelp();
         return;
      }
      if (y)
      {
         list.Change(y);
         list.Update();
      }
      this.UpdateButtonHints();
      this.fuseShowHelp();
   };

   // Y: APPLY; on a key binding: CLEAR.
   fuseOptions.Triangle = function(padIndex)
   {
      if (!this.fusePc)
      {
         this.fuseStockTriangle(padIndex);
         return;
      }
      if (this.fuseMode != "rows")
         return;
      var row = this.currentList == this.options ? this.fuseRows[this.options._I] : undefined;
      if (row.kind == "b")
      {
         if (_global.fusePc("binding_clear",String(this.options._I)) == true)
         {
            flash.external.ExternalInterface.call("playSound","MenuSelectEvent");
            this.fuseShowPage(this.categories._I);
         }
         return;
      }
      this.fuseApply();
   };

   // X on a key binding: ADD a key.
   fuseOptions.Square = function(padIndex)
   {
      if (!this.fusePc)
      {
         this.fuseStockSquare(padIndex);
         return;
      }
      var row = this.fuseMode == "rows" && this.currentList == this.options ? this.fuseRows[this.options._I] : undefined;
      if (row.kind == "b" && row.enabled)
         this.fuseBind(this.options._I,"add");
   };

   // LB / RB switch pages, not while a question or a key capture is open.
   fuseOptions.Tab = function(deltaValue)
   {
      if (!this.fusePc || this.fuseMode == "rows")
         this.fuseStockTab(deltaValue);
   };

   // Start closes the pause menu: not with the PC screen open.
   fuseOptions.Start = function(padIndex)
   {
      if (!this.fusePc)
         this.fuseStockStart(padIndex);
   };

   fuseOptions.Outro = function()
   {
      if (this.fuseMode == "capture")
         this.fuseEndCapture(true);
      clearInterval(this.fuseCompareTimer);
      delete this.fuseSlider;
      this.fuseStockOutro();
   };

   fuseOptions.fuseApply = function()
   {
      if (_global.fusePc("dirty") != true)
         return false;
      var applied = _global.fusePc("apply") == true;
      flash.external.ExternalInterface.call("playSound",applied ? "MenuSelectEvent" : "MenuErrorEvent");
      if (this.fuseMode == "rows")
         this.fuseShowPage(this.categories._I);
      this.fuseHelp(String(_global.fusePc("status")));
      return applied;
   };

   // Leaving with changes: APPLY / DISCARD / CANCEL in the right list.
   fuseOptions.fuseShowConfirm = function()
   {
      this.fuseMode = "confirm";
      var link = this.OPTION_MENU_LINK;
      this.fuseFill([{enum:-1,type:link,name:"APPLY CHANGES",value:0},
                     {enum:-1,type:link,name:"DISCARD CHANGES",value:0},
                     {enum:-1,type:link,name:"KEEP EDITING",value:0}]);
      this.UpdateSectionHeader("SAVE CHANGES?",this.categories._I);
      this.FocusRightSide();
      this.UpdateButtonHints();
      this.fuseHelp(_global.fusePc("pending_restart") == true ?
                    "Changes marked * take effect after the game restarts." : "");
   };

   fuseOptions.fuseConfirm = function(index)
   {
      if (index == 0 && !this.fuseApply())
         return;
      if (index == 1)
         _global.fusePc("discard");
      if (index <= 1)
      {
         var status = String(_global.fusePc("status"));
         this.fuseClose();
         this.fuseHelp(status);
      }
      else
         this.fuseLeaveConfirm();
   };

   fuseOptions.fuseLeaveConfirm = function()
   {
      this.fuseMode = "rows";
      this.FocusLeftSide();
      this.prevCategory = -1;
      this.fuseShowPage(this.categories._I);
   };
}
