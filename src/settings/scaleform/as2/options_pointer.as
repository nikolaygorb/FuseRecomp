// options_pointer.as - the mouse in the Settings screen, stock and PC (see pointer.as).
//
// Both lists are hit-tested; hovering moves the focused one, a click on the other one moves
// the focus there. Sliders follow the cursor while the left button is held: the stock ones
// through native's option_pressed (as left / right do), the PC ones through "set".
var fuseOptionsPointer = _global.lobby.Options.prototype;
if (fuseOptionsPointer != undefined && fuseOptionsPointer.fusePointerDrag == undefined)
{
   fuseOptionsPointer.fusePointerLists = function()
   {
      if (this.fuseMode == "capture" || this.categories == undefined)
         return [];
      if (this.currentList == this.categories)
         return [this.categories,this.options];
      return [this.options,this.categories];
   };

   fuseOptionsPointer.fusePointerSelect = function(hit)
   {
      if (hit.list == this.currentList)
      {
         if (hit.index == this.currentList._I)
            this.Select(0);
         return;
      }
      if (hit.list == this.categories)
      {
         if (this.fuseMode == "confirm")
            return;
         this.FocusLeftSide();
         if (hit.index != this.categories._I)
            this.ChangeSelection(0,hit.index - this.categories._I);
      }
      else
      {
         this.FocusRightSide();
         this.options.Set(hit.index);
         this.options.Update();
      }
      this.UpdateButtonHints();
      this.fuseShowHelp();
   };

   fuseOptionsPointer.fusePointerDrag = function(pointer, action, x, y)
   {
      if (action == "d")
      {
         var hit = this.fusePointerHit(x,y);
         if (hit.list != this.options || this.currentList != this.options ||
             !(hit.row instanceof _global.lobby.components.SliderListItem))
            return false;
         if (hit.index != this.options._I)
            this.ChangeSelection(0,hit.index - this.options._I);
         this.fuseSlider = hit.row;
         delete this.fuseSlider.fuseSent;
         this.fuseSlide(x);
         return true;
      }
      if (this.fuseSlider == undefined)
         return false;
      if (action == "m" || action == "u")
         this.fuseSlide(x);
      if (action == "u" || action == "b")
         delete this.fuseSlider;
      return action != "b";
   };

   fuseOptionsPointer.fuseSlide = function(x)
   {
      var slider = this.fuseSlider.content.slider;
      if (x < 0 || slider == undefined)
         return;
      var bounds = slider.getBounds(slider);
      var left = {x:bounds.xMin,y:0};
      var right = {x:bounds.xMax,y:0};
      slider.localToGlobal(left);
      slider.localToGlobal(right);
      if (right.x <= left.x)
         return;
      var fraction = Math.max(0,Math.min(1,(x - left.x) / (right.x - left.x)));
      var index = this.options._I;
      if (this.fusePc)
      {
         if (!this.fuseRows[index].enabled ||
             _global.fusePc("set",this.fusePages[this.categories._I],String(index),String(fraction)) != true)
            return;
         flash.external.ExternalInterface.call("playSound","MenuSliderMoveEvent");
         this.fuseShowPage(this.categories._I);
         return;
      }
      var data = this.fuseSlider.data;
      fraction = Math.round(fraction / this.sliderIncrement) * this.sliderIncrement;
      if (Math.abs(fraction - data.value) < 0.001 || fraction == this.fuseSlider.fuseSent)
         return;
      this.fuseSlider.fuseSent = fraction;
      flash.external.ExternalInterface.call(this.manager_ref + ":option_pressed",data.enum ? data.enum : index,fraction);
      flash.external.ExternalInterface.call("playSound","MenuSliderMoveEvent");
   };
}
