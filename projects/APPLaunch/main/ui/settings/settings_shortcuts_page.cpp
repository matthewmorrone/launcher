#include "settings_shortcuts_page.hpp"
#include "../model/global_hint_policy.hpp"
#include "../ui_global_hint.h"
#include "input_keys.h"
#include "keyboard_input.h"
#include "settings_fonts.hpp"
#include <string>
#include <utility>

#ifndef KEY_FN
#define KEY_FN 0x1d0
#endif
#ifndef KEY_RIGHTCTRL
#define KEY_RIGHTCTRL 97
#endif
#ifndef KEY_RIGHTALT
#define KEY_RIGHTALT 100
#endif
#ifndef KEY_LEFTMETA
#define KEY_LEFTMETA 125
#endif
#ifndef KEY_RIGHTMETA
#define KEY_RIGHTMETA 126
#endif

namespace {
constexpr uint32_t WHITE=0xFFFFFF, BLUE=0x65B8FF, MUTED=0x9AA6B2, SELECTED=0x16314A, GREEN=0x64D98B;
struct ActionRow { GlobalHintAction action; const char *name; const char *defaults; };
constexpr ActionRow ACTIONS[] = {
 {GlobalHintAction::BRIGHTNESS_UP,"Brightness +","Brightness Up"},
 {GlobalHintAction::BRIGHTNESS_DOWN,"Brightness -","Brightness Down"},
 {GlobalHintAction::VOLUME_UP,"Volume +","Volume Up"},
 {GlobalHintAction::VOLUME_DOWN,"Volume -","Volume Down"},
 {GlobalHintAction::TOGGLE_MUTE,"Mute","Mute key"},
 {GlobalHintAction::TAKE_SCREENSHOT,"Screenshot","Print or Ctrl+Alt+S"},
 {GlobalHintAction::RESET_LCD,"Reset LCD","Shift+F10"},
 {GlobalHintAction::SHOW_LOCK_HINT,"Lock hint","SYM"},
};
std::string binding_text(const GlobalHintBinding &b) {
 if (!b.configured) return {};
 std::string s;
 if (b.modifiers&KBD_MOD_CTRL) s+="Ctrl+";
 if (b.modifiers&KBD_MOD_ALT) s+="Alt+";
 if (b.modifiers&KBD_MOD_SHIFT) s+="Shift+";
 if (b.modifiers&KBD_MOD_LOGO) s+="Meta+";
 if (b.modifiers&KBD_MOD_FN) s+="Fn+";
 return s+b.symbol_name;
}
bool modifier_key(uint32_t k) {
 return k==KEY_FN||k==KEY_LEFTSHIFT||k==KEY_RIGHTSHIFT||k==KEY_LEFTCTRL||k==KEY_RIGHTCTRL||
        k==KEY_LEFTALT||k==KEY_RIGHTALT||k==KEY_LEFTMETA||k==KEY_RIGHTMETA;
}
}

LvSettingShortcutsPage3::LvSettingShortcutsPage3(lv_obj_t *parent,const NodeIter &node,std::function<void()> back)
 : node_(node) { LeaveSelfPage=std::move(back); create_ui(parent); }
LvSettingShortcutsPage3::~LvSettingShortcutsPage3() {
 ui_global_hint::set_shortcut_capture_active(false);
 if(keyboard_root_&&keyboard_event_dsc_)lv_obj_remove_event_dsc(keyboard_root_,keyboard_event_dsc_);
 if (ComponensObj) { lv_obj_delete(ComponensObj); ComponensObj=nullptr; }
}
void LvSettingShortcutsPage3::AnimateNextIn(std::function<void()> done){if(done)done();}
void LvSettingShortcutsPage3::AnimateNextOut(std::function<void()> done){if(done)done();}
void LvSettingShortcutsPage3::LoadNextPage(){}
void LvSettingShortcutsPage3::LeaveNextPage(){capturing_=false;ui_global_hint::set_shortcut_capture_active(false);if(LeaveSelfPage)LeaveSelfPage();}

void LvSettingShortcutsPage3::create_ui(lv_obj_t *parent) {
 if(!parent)return;
 ComponensObj=lv_obj_create(parent); lv_obj_set_size(ComponensObj,320,150); lv_obj_set_pos(ComponensObj,0,0);
 lv_obj_set_style_bg_color(ComponensObj,lv_color_black(),LV_PART_MAIN); lv_obj_set_style_bg_opa(ComponensObj,LV_OPA_COVER,LV_PART_MAIN);
 lv_obj_set_style_border_width(ComponensObj,0,LV_PART_MAIN); lv_obj_set_style_pad_all(ComponensObj,0,LV_PART_MAIN);
 lv_obj_remove_flag(ComponensObj,LV_OBJ_FLAG_SCROLLABLE);
 keyboard_root_=lv_screen_active();
 if(keyboard_root_&&LV_EVENT_KEYBOARD!=0)keyboard_event_dsc_=lv_obj_add_event_cb(keyboard_root_,keyboard_event_cb,static_cast<lv_event_code_t>(LV_EVENT_KEYBOARD),this);
 title_=lv_label_create(ComponensObj); lv_obj_set_pos(title_,7,2); lv_obj_set_style_text_color(title_,lv_color_hex(BLUE),LV_PART_MAIN);
 lv_obj_set_style_text_font(title_,settings_fonts::sans(16),LV_PART_MAIN);
 for(auto &row:rows_){row=lv_label_create(ComponensObj);lv_obj_set_width(row,306);lv_obj_set_style_text_font(row,settings_fonts::sans(12),LV_PART_MAIN);lv_obj_set_style_pad_left(row,3,LV_PART_MAIN);lv_obj_set_style_pad_right(row,3,LV_PART_MAIN);}
 help_=lv_label_create(ComponensObj);lv_obj_set_pos(help_,7,135);lv_obj_set_style_text_color(help_,lv_color_hex(MUTED),LV_PART_MAIN);lv_obj_set_style_text_font(help_,settings_fonts::sans(11),LV_PART_MAIN);
 render();
}
void LvSettingShortcutsPage3::render(){
 if(!title_||!help_)return;
 lv_label_set_text(title_,capturing_?"Press shortcut key":"Keyboard shortcuts");
 for(unsigned i=0;i<rows_.size();++i){
  auto binding=global_hint_binding(ACTIONS[i].action); std::string right=binding.configured?binding_text(binding):ACTIONS[i].defaults;
  std::string line=std::string(i==selected_?"> ":"  ")+ACTIONS[i].name+"   "+right;
  lv_label_set_text(rows_[i],line.c_str()); lv_obj_set_pos(rows_[i],5,22+static_cast<int>(i)*14);
  lv_obj_set_style_bg_color(rows_[i],lv_color_hex(i==selected_?SELECTED:0),LV_PART_MAIN);
  lv_obj_set_style_bg_opa(rows_[i],i==selected_?LV_OPA_COVER:LV_OPA_TRANSP,LV_PART_MAIN);
  lv_obj_set_style_text_color(rows_[i],lv_color_hex(binding.configured?GREEN:WHITE),LV_PART_MAIN);
 }
 lv_label_set_text(help_,capturing_?"Press a key or combo · Esc cancels":"Enter maps · Back returns");
}
void LvSettingShortcutsPage3::handle_keyboard(lv_event_t *event){
 if(!event||lv_event_get_code(event)!=static_cast<lv_event_code_t>(LV_EVENT_KEYBOARD))return;
 auto *item=static_cast<const key_item*>(lv_event_get_param(event)); if(!item)return;
 if(capturing_){
  if(item->key_state==KBD_KEY_PRESSED&&item->key_code==KEY_ESC){capturing_=false;ui_global_hint::set_shortcut_capture_active(false);}
  else if(item->key_state==KBD_KEY_PRESSED&&!modifier_key(item->key_code)&&item->sym_name[0]){
   global_hint_set_binding(ACTIONS[selected_].action,item->key_code,item->mods,item->sym_name);
   capturing_=false;ui_global_hint::set_shortcut_capture_active(false);
  }
  render();lv_event_stop_processing(event);return;
 }
 if(item->key_state!=KBD_KEY_PRESSED)return;
 if(item->key_code==KEY_UP)selected_=selected_?selected_-1:7;
 else if(item->key_code==KEY_DOWN)selected_=(selected_+1)%8;
 else if(item->key_code==KEY_ENTER||item->key_code==KEY_RIGHT){capturing_=true;ui_global_hint::set_shortcut_capture_active(true);}
 else if(item->key_code==KEY_BACKSPACE||item->key_code==KEY_LEFT||item->key_code==KEY_ESC){LeaveNextPage();}
 else return;
 render();lv_event_stop_processing(event);
}
void LvSettingShortcutsPage3::keyboard_event_cb(lv_event_t *event){
 auto *self=static_cast<LvSettingShortcutsPage3*>(lv_event_get_user_data(event));
 if(self)self->handle_keyboard(event);
}
std::unique_ptr<DComponens::LvglComponensBase> settings_shortcuts_page_factory(lv_obj_t *parent,const NodeIter &node,std::function<void()> back){
 return std::make_unique<LvSettingShortcutsPage3>(parent,node,std::move(back));
}
