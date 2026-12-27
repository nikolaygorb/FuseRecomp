// options_rows.as - the rows of the PC screen (see options.as), drawn with the stock items:
//   t toggle  -> BooleanListItem       (A toggles, left / right too)
//   c choice  -> MultiSelectListItem   (A: next, left / right: previous / next)
//   s slider  -> SliderListItem        (left / right, or drag it with the mouse)
//   b binding -> MultiSelectListItem   (A: change, X: add a key, Y: clear)
//   a action  -> MenuLinkItem          (A: the graphics comparison)
// FusePcSettings "page" gives one line per row: label, kind, value, level, enabled (1/0),
// restart mark ("*": takes effect after a restart, "**": waiting for one).
var fuseRows = _global.lobby.Options.prototype;
if (fuseRows != undefined && fuseRows.fuseShowPage == undefined)
{
   fuseRows.fuseVisibleRows = 9;
   // The help text under the categories: the left column's width, a little smaller than
   // the "_SYSTEM" title it copies its font from.
   fuseRows.fuseHelpWidth = 300;
   fuseRows.fuseHelpScale = 0.85;

   fuseRows.fuseReadRows = function(page)
   {
      var rows = [];
      var text = _global.fusePc("page",page);
      if (typeof(text) != "string" || text.length == 0)
         return rows;
      var lines = text.split("\n");
      for (var index = 0; index < lines.length; index++)
      {
         var field = lines[index].split("\t");
         rows.push({label:field[0],kind:field[1],value:field[2],level:Number(field[3]),
                    enabled:field[4] == "1",restart:field[5]});
      }
      return rows;
   };

   fuseRows.fuseItem = function(row)
   {
      var name = row.restart.length > 0 ? row.label + " " + row.restart : row.label;
      if (row.kind == "t")
         return {enum:-1,type:this.OPTION_BOOLEAN,name:name,value:row.level == 1};
      if (row.kind == "s")
         return {enum:-1,type:this.OPTION_SLIDER,name:name + "   " + row.value,value:row.level};
      if (row.kind == "a")
         return {enum:-1,type:this.OPTION_MENU_LINK,name:name,value:0};
      return {enum:-1,type:this.OPTION_MULTI_SELECT,name:name,value:[0,row.value]};
   };

   // The right list shows `data`; its items are made again only when their kinds change.
   fuseRows.fuseFill = function(data)
   {
      var list = this.right_menu.options;
      var templates = [];
      for (var index = 0; index < data.length; index++)
         templates.push(this.GetTemplateFromType(data[index].type));
      var kinds = templates.join(",");
      this.fuseWatchSlots(list);
      if (kinds != list.fuseTemplates)
      {
         list.fuseSlots = undefined;
         list.SetOptionTemplateNames(templates);
         list.Refresh([],true);
         list.fuseTemplates = kinds;
         list.fuseSlots = templates.slice(0);
      }
      list._visibleI = Math.min(data.length,this.fuseVisibleRows) - 1;
      list.Refresh(data,false);
   };

   // The stock list makes an item for a slot once, from the row it shows first, while rows of
   // other kinds scroll through that slot.
   fuseRows.fuseWatchSlots = function(list)
   {
      if (list.fuseStockUpdate != undefined)
         return;
      list.fuseStockUpdate = list.Update;
      list.fuseScreen = this;
      list.Update = function()
      {
         if (this.fuseSlots != undefined)
            this.fuseScreen.fuseFitSlots(this);
         this.fuseStockUpdate();
         if (this.fuseSlots != undefined && this.fuseScreen.fuseMode == "rows")
            this.fuseScreen.fuseDim(this);
      };
   };

   fuseRows.fuseFitSlots = function(list)
   {
      for (var slot = 0; slot <= list._visibleI; slot++)
      {
         var index = slot + list._offsetI;
         var template = list.optionTemplateNames[index];
         if (template == undefined || template == list.fuseSlots[slot])
            continue;
         list.fuseSlots[slot] = template;
         list["option" + slot].removeMovieClip();
         // Not at depth `slot`: the stock list swaps the depths of the items it selects.
         var item = list.attachMovie(template,"option" + slot,list.getNextHighestDepth());
         item.default_width = item._width;
         item.default_height = item._height;
         item.locked = false;
         item.index = index;
         item.data = list.listArray[index];
         list.UnselectOption(item);
      }
   };

   fuseRows.fuseShowPage = function(index)
   {
      var list = this.right_menu.options;
      var keep = index == this.prevCategory ? list._I : 0;
      this.fuseRows = this.fuseReadRows(this.fusePages[index]);
      var data = [];
      for (var row = 0; row < this.fuseRows.length; row++)
         data.push(this.fuseItem(this.fuseRows[row]));
      this.fuseFill(data);
      if (this.currentList == list)
      {
         list.Set(Math.max(0,Math.min(keep,data.length - 1)));
         list.Update();
      }
      this.UpdateSectionHeader(this.fuseTitles[index],index);
      this.prevCategory = index;
      this.UpdateButtonHints();
      this.fuseShowHelp();
   };

   // Rows that can't be changed now are dimmed; `available` false dims them all.
   fuseRows.fuseDim = function(list, available)
   {
      for (var slot = 0; slot <= list._visibleI; slot++)
      {
         var item = list["option" + slot];
         if (item == undefined)
            continue;
         var enabled = available == undefined ? this.fuseRows[item.index].enabled : available;
         item._alpha = enabled ? 100 : 35;
      }
   };

   fuseRows.fuseSelect = function()
   {
      if (this.fuseMode == "capture")
         return;
      if (this.currentList == this.categories)
      {
         this.FocusRightSide();
         this.UpdateButtonHints();
         this.fuseShowHelp();
         return;
      }
      var index = this.right_menu.options._I;
      if (this.fuseMode == "confirm")
      {
         this.fuseConfirm(index);
         return;
      }
      var row = this.fuseRows[index];
      if (!row.enabled)
         flash.external.ExternalInterface.call("playSound","MenuErrorEvent");
      else if (row.kind == "b")
         this.fuseBind(index,"replace");
      else if (row.kind == "a")
         this.fuseCompare();
      else if (row.kind == "t" || row.kind == "c")
         this.fuseMove(index,1);
   };

   fuseRows.fuseMove = function(index, direction)
   {
      if (_global.fusePc("move",this.fusePages[this.categories._I],String(index),String(direction)) != true)
         return;
      var row = this.fuseRows[index];
      flash.external.ExternalInterface.call("playSound",row.kind == "s" ? "MenuSliderMoveEvent" : "MenuSelectEvent");
      this.fuseShowPage(this.categories._I);
   };

   fuseRows.fuseCompare = function()
   {
      var refusal = String(_global.fusePc("compare"));
      flash.external.ExternalInterface.call("playSound",refusal.length > 0 ? "MenuErrorEvent" : "MenuSelectEvent");
      if (refusal.length > 0)
      {
         this.fuseHelp(refusal);
         return;
      }
      clearInterval(this.fuseCompareTimer);
      this.fuseCompareTimer = setInterval(this,"fusePollCompare",50);
   };

   fuseRows.fusePollCompare = function()
   {
      if (_global.fusePc("compare_poll") != true)
         return;
      clearInterval(this.fuseCompareTimer);
      delete this.fuseCompareTimer;
      this.fuseShowPage(this.categories._I);
   };

   // A key or mouse button for a binding: native listens to the window (input/capture.cpp).
   fuseRows.fuseBind = function(index, mode)
   {
      if (_global.fusePc("binding_begin",String(index),mode) != true)
         return;
      flash.external.ExternalInterface.call("playSound","MenuSelectEvent");
      this.fuseMode = "capture";
      var item = this.right_menu.options.CurrentOption;
      item.data.value = [0,"PRESS A KEY"];
      item.Refresh();
      this.fuseHelp((mode == "add" ? "Add a key to " : "New key for ") + this.fuseRows[index].label +
                    ": press a key or mouse button. Esc cancels.");
      this.fuseCaptureUntil = getTimer() + 10000;
      this.fuseCaptureTimer = setInterval(this,"fusePollCapture",50);
      this.UpdateButtonHints();
   };

   fuseRows.fusePollCapture = function()
   {
      if (getTimer() >= this.fuseCaptureUntil)
         this.fuseEndCapture(true);
      else if (_global.fusePc("binding_poll") == true)
         this.fuseEndCapture(false);
   };

   fuseRows.fuseEndCapture = function(cancel)
   {
      clearInterval(this.fuseCaptureTimer);
      delete this.fuseCaptureTimer;
      if (cancel)
         _global.fusePc("binding_cancel");
      this.fuseMode = "rows";
      this.fuseShowPage(this.categories._I);
   };

   fuseRows.UpdateButtonHints = function()
   {
      if (!this.fusePc)
      {
         this.fuseStockUpdateButtonHints();
         return;
      }
      var loc = _global.g.Loc;
      var hints = [];
      if (this.fuseMode == "capture")
      {
         this.left_menu.button_hints_list.Refresh([[18,"CANCEL"]],true);
         return;
      }
      var row = this.fuseMode == "rows" && this.currentList == this.options ? this.fuseRows[this.options._I] : undefined;
      if (this.fuseMode == "confirm" || this.currentList == this.categories)
         hints.push([15,loc.Localize("LOBBY_SELECT")]);
      else if (row.kind == "b")
      {
         hints.push([15,"CHANGE"]);
         hints.push([16,"ADD KEY"]);
         hints.push([17,"CLEAR"]);
      }
      else if (row.kind == "t")
         hints.push([15,loc.Localize("LOBBY_TOGGLE")]);
      else if (row.kind == "c" || row.kind == "a")
         hints.push([15,loc.Localize("LOBBY_SELECT")]);
      if (this.fuseMode == "rows" && row.kind != "b" && _global.fusePc("dirty") == true)
         hints.push([17,"APPLY"]);
      hints.push([18,loc.Localize("LOBBY_BACK")]);
      this.left_menu.button_hints_list.Refresh(hints,true);
   };

   // The text under the categories: what the focused row does, why it is locked, what APPLY did.
   fuseRows.fuseShowHelp = function()
   {
      if (!this.fusePc || this.fuseMode != "rows")
         return;
      var text;
      if (this.currentList == this.categories)
      {
         text = String(_global.fusePc("status"));
         text = (text.length > 0 ? text + "\n" : "") + "* takes effect after the game restarts.";
      }
      else
         text = _global.fusePc("help",this.fusePages[this.categories._I],String(this.options._I));
      this.fuseHelp(typeof(text) == "string" ? text : "");
   };

   fuseRows.fuseHelp = function(text)
   {
      var menu = this.left_menu;
      var field = menu.fuse_help;
      if (field == undefined)
      {
         if (text.length == 0)
            return;
         var source = menu.system_title.txt;
         // As wide as the left column: the right panel starts about 320 units right of it.
         menu.createTextField("fuse_help",menu.getNextHighestDepth(),0,0,this.fuseHelpWidth,40);
         field = menu.fuse_help;
         field.embedFonts = source.embedFonts;
         field.selectable = false;
         field.multiline = true;
         field.wordWrap = true;
         field.autoSize = "left";
         var format = source.getTextFormat();
         format.align = "left";
         format.size = Math.round(format.size * this.fuseHelpScale);
         field.setNewTextFormat(format);
      }
      var list = this.categories;
      var last = list["option" + list._visibleI];
      field._x = list._x + list.option._x;
      field._y = list._y + (last != undefined ? last._y + last._height : 0) + 24;
      field.text = text;
      field._visible = text.length > 0;
   };
}
