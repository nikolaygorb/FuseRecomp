// hud_wide.as - the HUD movie (HUD.swf) on a screen wider than 16:9 (native: src/aspect).
//
// Native draws Scaleform in the centred 16:9 part of a wider frame: its viewport narrowed by
// `scale` = 16:9 / the frame's shape. The HUD's full-screen layers are widened back here, about
// the screen's centre, so they reach the sides: the low-health blood (health, health_mc); the
// sniper scope (scope, sniper_scope) keeps its round shape and gets black bars beyond its dark
// surround. While one of them shows,
// FusePcSettings "hud_wide" "1" tells native to draw Scaleform unclipped (otherwise the 16:9
// part cuts them); the reply is the scale. At 16:9 the scale is 1 and nothing changes.
// Depth -1 (timeline depth 16383, unused): the HUD places clips at getNextHighestDepth().
var fuseWide = this.createEmptyMovieClip("fuse_wide", -1);
fuseWide.hud = this;
fuseWide.scale = 1;
fuseWide.shown = false;
fuseWide.wait = 0;

// The clip and its parents up to the HUD are visible.
fuseWide.Shown = function(clip)
{
   if (clip == undefined || clip._name == undefined)
      return false;
   for (var c = clip; c != undefined && c != this.hud; c = c._parent)
   {
      if (!c._visible || c._alpha <= 0)
         return false;
   }
   return true;
};

// The clip as the game placed it, widened by 1 / scale about the screen's centre.
fuseWide.Widen = function(clip)
{
   if (clip == undefined || clip._name == undefined)
      return;
   // The game's placement, kept until the game places the clip anew.
   if (clip.fuseX == undefined || Math.abs(clip._x - clip.fuseX) > 0.1 ||
       Math.abs(clip._xscale - clip.fuseXScale) > 0.1)
   {
      clip.fuseGameX = clip._x;
      clip.fuseGameXScale = clip._xscale;
   }
   // The screen's centre in the HUD's coordinates (split-screen moves the HUD's root).
   var width = this.hud.real_screen_width;
   var centre = (width > 0 ? width : 1280) / 2 - this.hud._x;
   var x = centre + (clip.fuseGameX - centre) / this.scale;
   var xscale = clip.fuseGameXScale / this.scale;
   if (Math.abs(clip._x - x) > 0.01)
      clip._x = x;
   if (Math.abs(clip._xscale - xscale) > 0.01)
      clip._xscale = xscale;
   clip.fuseX = clip._x;
   clip.fuseXScale = clip._xscale;
};

// Black bars left and right of the scope's surround, in its own coordinates (they follow its
// fades and zoom). Beyond the stage: drawn only while native leaves Scaleform unclipped.
fuseWide.Bars = function(scope)
{
   if (scope == undefined || scope._name == undefined || scope.fuse_bars != undefined)
      return;
   var box = scope.getBounds(scope);
   if (!(box.xMax > box.xMin) || !(box.yMax > box.yMin))
      return;
   var bars = scope.createEmptyMovieClip("fuse_bars", -1);
   var far = 4000;
   var overlap = 2;
   var colour = 0x040505;  // The surround's edge.
   bars.beginFill(colour, 100);
   bars.moveTo(box.xMin - far, box.yMin);
   bars.lineTo(box.xMin + overlap, box.yMin);
   bars.lineTo(box.xMin + overlap, box.yMax);
   bars.lineTo(box.xMin - far, box.yMax);
   bars.lineTo(box.xMin - far, box.yMin);
   bars.endFill();
   bars.beginFill(colour, 100);
   bars.moveTo(box.xMax - overlap, box.yMin);
   bars.lineTo(box.xMax + far, box.yMin);
   bars.lineTo(box.xMax + far, box.yMax);
   bars.lineTo(box.xMax - overlap, box.yMax);
   bars.lineTo(box.xMax - overlap, box.yMin);
   bars.endFill();
};

fuseWide.onEnterFrame = function()
{
   var hud = this.hud;
   var shown = this.Shown(hud.health.blood) || this.Shown(hud.scope);
   // On a change, and twice a second (native forgets the report after a second).
   if (shown != this.shown || --this.wait <= 0)
   {
      this.shown = shown;
      this.wait = 15;
      var reply = Number(flash.external.ExternalInterface.call("FusePcSettings", "hud_wide", shown ? "1" : "0"));
      this.scale = (reply >= 0.25 && reply <= 1) ? reply : 1;
   }
   this.Widen(hud.health);
   this.Bars(hud.scope);
};
