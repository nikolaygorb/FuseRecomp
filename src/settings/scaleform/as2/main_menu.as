// main_menu.as - EXIT GAME at the end of the main menu's SYSTEM group (lobby.Main).
//
// RefreshMainMenu rebuilds options_list and shows it; the entry goes in right after XBOX
// LIVE PARTY (before the debug entries) and the list is shown again. The demo keeps its own
// QUIT DEMO entry.
var fuseMain = _global.lobby.Main.prototype;
if (fuseMain != undefined && fuseMain.fuseStockRefreshMainMenu == undefined)
{
   fuseMain.fuseStockRefreshMainMenu = fuseMain.RefreshMainMenu;
   fuseMain.fuseStockSelect = fuseMain.Select;

   fuseMain.RefreshMainMenu = function(showLobbyDebug, showNewGame, isConnectedToBlaze)
   {
      this.fuseStockRefreshMainMenu(showLobbyDebug,showNewGame,isConnectedToBlaze);
      if (_level0.demoMode)
         return;
      var list = this.options_list;
      var at = list.length;
      for (var index = 0; index < list.length; index++)
      {
         if (list[index].mode == "settings")
            at = index + 1;
         else if (list[index].sublist[0].mode == "xbox_party_join")
            at = index + 1;
      }
      // The pause menu's string, in the game's language; the key itself when not loaded here.
      var label = _global.g.Loc.Localize("HUD_EXIT_GAME");
      if (label == "HUD_EXIT_GAME")
         label = "Exit game";
      var exit = {text:label.toUpperCase(),mode:"fuse_exit_game",
                  description:"Close the game and return to the desktop.",somethingNew:false};
      list.splice(at,0,exit);
      // The gap before the debug entries moves down with them.
      var gaps = this.options.listDeltaArray;
      for (var gap = list.length - 1; gap > at; gap--)
         gaps[gap] = gaps[gap - 1];
      gaps[at] = 0;
      this.options.Refresh(list,true);
   };

   fuseMain.Select = function()
   {
      if (this.currentList.CurrentOption.data.mode != "fuse_exit_game")
      {
         this.fuseStockSelect();
         return;
      }
      flash.external.ExternalInterface.call("playSound","MenuSelectEvent");
      _global.fusePc("exit");
   };
}
