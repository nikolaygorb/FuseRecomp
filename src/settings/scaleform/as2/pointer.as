// pointer.as - the bridge to native and the mouse in every lobby screen.
//
// _global.fusePc(command, ...) calls ExternalInterface "FusePcSettings" (native:
// src/settings/scaleform/external_interface_hook.cpp). Every screen of the lobby and pause
// movies extends lobby.components.Menu; once it takes input (Menu.Input) it is watched here.
// The focused one polls native for the cursor's events (src/mouse/menu_pointer.cpp):
//   m move, d / u left button down / up, b right click (Back), + / - wheel up / down,
//   < / > Shift + wheel (left / right), [ / ] side buttons (LB / RB), s middle button (Start).
// Screens adapt this with fusePointerLists / fusePointerSelect / fusePointerDrag.
if (_global.fusePc == undefined)
{
   _global.fusePc = function(command, a, b, c)
   {
      if (c != undefined)
         return flash.external.ExternalInterface.call("FusePcSettings",command,a,b,c);
      if (b != undefined)
         return flash.external.ExternalInterface.call("FusePcSettings",command,a,b);
      if (a != undefined)
         return flash.external.ExternalInterface.call("FusePcSettings",command,a);
      return flash.external.ExternalInterface.call("FusePcSettings",command);
   };
}

if (_global.fusePointer == undefined)
{
   _global.fusePointer = new Object();
   _global.fusePointer.menus = [];

   _global.fusePointer.Watch = function(menu)
   {
      for (var index = 0; index < this.menus.length; index++)
      {
         if (this.menus[index] == menu)
            return;
      }
      this.menus.push(menu);
      if (this.timer == undefined)
         this.timer = setInterval(this,"Poll",16);
   };

   // The screen input goes to, if any; drops screens that were unloaded.
   _global.fusePointer.Active = function()
   {
      for (var index = this.menus.length - 1; index >= 0; index--)
      {
         var menu = this.menus[index];
         if (menu._name == undefined || menu._parent == undefined)
         {
            this.menus.splice(index,1);
            continue;
         }
         if (menu.fusePointerReady())
            return menu;
      }
      return undefined;
   };

   // The button of the shown legend (lobby.components.ButtonHintItem, data [button, text])
   // under the point, in `clip` and the clips it holds.
   _global.fusePointer.FindHint = function(clip, x, y, depth)
   {
      if (depth > 6 || !clip._visible || clip._alpha <= 0)
         return undefined;
      for (var name in clip)
      {
         var child = clip[name];
         if (typeof(child) != "movieclip" || child._parent != clip)
            continue;
         if (child instanceof _global.lobby.components.ButtonHintItem)
         {
            if (child._visible && child._alpha > 0 && child.data != undefined && child.hitTest(x,y,false))
               return child.data[0];
         }
         else
         {
            var found = this.FindHint(child,x,y,depth + 1);
            if (found != undefined)
               return found;
         }
      }
      return undefined;
   };

   _global.fusePointer.Poll = function()
   {
      var menu = this.Active();
      if (menu != this.menu)
      {
         this.menu = menu;
         delete this.down;
         this.key = menu == undefined ? undefined : String(menu) + ":" + getTimer();
      }
      if (menu == undefined)
      {
         if (!this.released)
            _global.fusePc("pointer_release");
         this.released = true;
         if (this.menus.length == 0)
         {
            clearInterval(this.timer);
            delete this.timer;
         }
         return;
      }
      this.released = false;
      var events = _global.fusePc("pointer",this.key);
      if (typeof(events) != "string" || events == "!")
      {
         delete this.down;
         return;
      }
      var samples = events.split(";");
      for (var index = 0; index < samples.length - 1; index++)
      {
         var event = samples[index].split(",");
         menu.fusePointerEvent(this,event[0],Number(event[1]),Number(event[2]));
         if (this.Active() != menu)
         {
            delete this.down;
            return;
         }
      }
   };
}

var fuseMenu = _global.lobby.components.Menu.prototype;
if (fuseMenu != undefined && fuseMenu.fusePointerInput == undefined)
{
   fuseMenu.fusePointerInput = fuseMenu.Input;

   fuseMenu.Input = function()
   {
      this.fusePointerInput();
      _global.fusePointer.Watch(this);
   };

   // The same test Menu.Input's key listener makes, and the screen is shown.
   fuseMenu.fusePointerReady = function()
   {
      if (this._focusRoot.current_focus != this || !_global.lobby.components.Menu._controlsEnabled ||
          !this.CanControl(0))
         return false;
      for (var clip = this; clip != undefined; clip = clip._parent)
      {
         if (!clip._visible || clip._alpha <= 0)
            return false;
      }
      return true;
   };

   // The lists the cursor works on; the first one has the focus.
   fuseMenu.fusePointerLists = function()
   {
      if (this.currentList != undefined)
         return [this.currentList];
      if (this.left_menu.options != undefined)
         return [this.left_menu.options];
      if (this.options != undefined)
         return [this.options];
      return [];
   };

   // The row under the point: {list, index (in the list's data), row (its clip)}.
   fuseMenu.fusePointerHit = function(x, y)
   {
      var lists = this.fusePointerLists();
      for (var number = 0; number < lists.length; number++)
      {
         var list = lists[number];
         if (list == undefined || !list._visible || list.listArray == undefined)
            continue;
         for (var slot = 0; slot <= list._visibleI; slot++)
         {
            var row = list["option" + slot];
            if (row != undefined && row._visible && row.index < list.listArray.length && row.hitTest(x,y,false))
               return {list:list,index:row.index,row:row};
         }
      }
      return undefined;
   };

   fuseMenu.fusePointerEvent = function(pointer, action, x, y)
   {
      if (this.fusePointerDrag != undefined && this.fusePointerDrag(pointer,action,x,y))
         return;
      if (action == "b")
      {
         delete pointer.down;
         this.Back(0);
         return;
      }
      if (action == "s")
      {
         this.Start(0);
         return;
      }
      if (action == "[" || action == "]")
      {
         this.Tab(action == "[" ? -1 : 1,0);
         return;
      }
      if (action == "+" || action == "-")
      {
         this.ChangeSelection(0,action == "+" ? -1 : 1,0);
         return;
      }
      if (action == "<" || action == ">")
      {
         this.ChangeSelection(action == "<" ? -1 : 1,0,0);
         return;
      }
      var hit = x >= 0 && y >= 0 ? this.fusePointerHit(x,y) : undefined;
      if (hit != undefined && (action == "m" || action == "d"))
         this.fusePointerHover(hit);
      if (action == "d")
         pointer.down = hit == undefined ? "none" : hit;
      else if (action == "u")
      {
         var down = pointer.down;
         delete pointer.down;
         if (hit != undefined && down.list == hit.list && down.index == hit.index)
            this.fusePointerSelect(hit);
         else if (hit == undefined && down == "none")
         {
            var button = x >= 0 && y >= 0 ? _global.fusePointer.FindHint(this,x,y,0) : undefined;
            if (button != undefined)
               this.fusePointerButton(button);
            else if (this.fusePointerAnywhere)
               this.Select(0);
         }
      }
   };

   // A click on a button legend ("A SELECT", "X UPGRADE", "B BACK") presses that button.
   fuseMenu.fusePointerButton = function(button)
   {
      if (button == 15)
         this.Select(0);
      else if (button == 16)
         this.Square(0);
      else if (button == 17)
         this.Triangle(0);
      else if (button == 18)
         this.Back(0);
   };

   // The focused list follows the cursor.
   fuseMenu.fusePointerHover = function(hit)
   {
      var list = this.fusePointerLists()[0];
      if (hit.list == list && hit.index != list._I)
         this.ChangeSelection(0,hit.index - list._I,0);
   };

   // A click on the focused row is A.
   fuseMenu.fusePointerSelect = function(hit)
   {
      var list = this.fusePointerLists()[0];
      if (hit.list == list && hit.index == list._I)
         this.Select(0);
   };
}

// PRESS START: a click anywhere goes on.
var fuseTitle = _global.lobby.TitleScreen.prototype;
if (fuseTitle != undefined && fuseTitle.fusePointerAnywhere == undefined)
{
   fuseTitle.fusePointerAnywhere = true;
   fuseTitle.fusePointerLists = function()
   {
      return [];
   };
}

// SKILLS (pause): a grid (lobby.components.SkillList) whose items are option<row>_<col>.
// Hovering selects the skill as the stick would (ChangeSelection shows its description),
// a click on it is A (details); the legends do X (upgrade) and B.
var fuseSkills = _global.pause.SkillTree.prototype;
if (fuseSkills != undefined && fuseSkills.fusePointerSkills == undefined)
{
   fuseSkills.fusePointerSkills = true;

   fuseSkills.fusePointerLists = function()
   {
      var content = this.panel.content;
      if (content.showingConfirmation || content.showingDetails || content.options == undefined)
         return [];
      return [content.options];
   };

   fuseSkills.fusePointerHit = function(x, y)
   {
      var list = this.fusePointerLists()[0];
      if (list == undefined || !list._visible)
         return undefined;
      for (var name in list)
      {
         var item = list[name];
         if (typeof(item) == "movieclip" && item._parent == list && name != "option" &&
             name.indexOf("option") == 0 && item.index != undefined && item._visible &&
             item.hitTest(x,y,false))
            return {list:list,index:item.index,row:item};
      }
      return undefined;
   };

   fuseSkills.fusePointerHover = function(hit)
   {
      var list = hit.list;
      if (hit.index == list._I)
         return;
      // GridList.Update unselects only the option at _lastI, which ChangeGrid sets to the new
      // index: the previous skill is unselected here.
      var previous = list.CurrentOption;
      list.Set(hit.index);
      this.ChangeSelection(0,0);
      if (previous != undefined && previous != list.CurrentOption)
         list.UnselectOption(previous);
   };
}

// The pause menu has no currentList: the options on the left, or the players on the right.
var fusePause = _global.pause.PauseMenu.prototype;
if (fusePause != undefined && fusePause.fusePointerPause == undefined)
{
   fusePause.fusePointerPause = true;
   fusePause.fusePointerLists = function()
   {
      if (this.quitPromptOpen || this.confirmationPopupShown)
         return [];
      return [this.agentListActive ? this.right_menu.options : this.left_menu.options];
   };
}
