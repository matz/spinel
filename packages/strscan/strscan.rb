# Spinel bundled `strscan` -- a carried-C spin package (Path B typed object).
#
# StringScanner is a native-bound class: the struct and every method live in
# this package's C (sp_strscan.c, linked only when `require "strscan"`
# appears), and the declarations below are the compiler's entire knowledge of
# it. `:regexp` args accept a regex literal at the call site (compiled to the
# generated program's sp_re_pat_<n> pattern); `:self` returns the receiver.
# Each pattern method is bound twice: a String pattern (the `[:string]`
# binding) matches its text literally.
# `:string?` returns are nullable (NULL stays a nil-able string, matching the
# scanner's no-match results).
module StringScannerPackage
  native_lib "strscan"
  native_obj "packages/strscan/sp_strscan.o"

  native_struct "StringScanner", "sp_StringScanner"
  native_subclass "packages/strscan/sp_strscan.h", "sp_StringScanner_scan_gc"
  native_new [:string], "sp_StringScanner_new"
  # StringScanner.new(str, fixed_anchor: true): the keywords are the
  # optional argument's Hash, as CRuby's initialize reads them (its
  # obsolete `dup` argument, any other value, is ignored)
  native_new [:string, :any], "sp_StringScanner_new_opt"

  native_method :scan,       [:regexp], :nstring, "sp_StringScanner_scan"
  native_method :scan,       [:string], :nstring, "sp_StringScanner_scan_str"
  native_method :check,      [:regexp], :nstring, "sp_StringScanner_check"
  native_method :check,      [:string], :nstring, "sp_StringScanner_check_str"
  native_method :scan_until, [:regexp], :nstring, "sp_StringScanner_scan_until"
  native_method :scan_until, [:string], :nstring, "sp_StringScanner_scan_until_str"
  native_method :check_until, [:regexp], :nstring, "sp_StringScanner_check_until"
  native_method :check_until, [:string], :nstring, "sp_StringScanner_check_until_str"
  native_method :match?,     [:regexp], :any,     "sp_StringScanner_match_q"
  native_method :match?,     [:string], :any,     "sp_StringScanner_match_q_str"
  native_method :skip,       [:regexp], :any,     "sp_StringScanner_skip"
  native_method :skip,       [:string], :any,     "sp_StringScanner_skip_str"
  native_method :exist?,     [:regexp], :any,     "sp_StringScanner_exist_q"
  native_method :exist?,     [:string], :any,     "sp_StringScanner_exist_q_str"
  native_method :skip_until, [:regexp], :any,     "sp_StringScanner_skip_until"
  native_method :skip_until, [:string], :any,     "sp_StringScanner_skip_until_str"
  native_method :dup,        [], :self,           "sp_StringScanner_dup"
  native_method :clone,      [], :self,           "sp_StringScanner_dup"
  native_method :[],         [:int], :nstring,    "sp_StringScanner_aref"
  native_method :[],         [:string], :nstring, "sp_StringScanner_aref_name"
  native_method :[],         [:any], :nstring,    "sp_StringScanner_aref_any"
  native_method :matched,    [], :nstring,        "sp_StringScanner_matched"
  native_method :matched?,   [], :bool,           "sp_StringScanner_matched_p"
  native_method :matched_size, [], :any,          "sp_StringScanner_matched_size"
  native_method :captures,   [], :any,            "sp_StringScanner_captures"
  native_method :named_captures, [], :any,        "sp_StringScanner_named_captures"
  native_method :values_at,  [:rest], :any,       "sp_StringScanner_values_at"
  native_method :pos,        [], :int,            "sp_StringScanner_pos"
  native_method :charpos,    [], :int,            "sp_StringScanner_charpos"
  native_method :pos=,       [:int], :int,        "sp_StringScanner_pos_set"
  native_method :eos?,       [], :bool,           "sp_StringScanner_eos_p"
  native_method :getch,      [], :nstring,        "sp_StringScanner_getch"
  native_method :peek,       [:int], :string,     "sp_StringScanner_peek"
  native_method :get_byte,   [], :nstring,        "sp_StringScanner_get_byte"
  native_method :scan_byte,  [], :any,            "sp_StringScanner_scan_byte"
  native_method :peek_byte,  [], :any,            "sp_StringScanner_peek_byte"
  native_method :unscan,     [], :self,           "sp_StringScanner_unscan"
  native_method :rest,       [], :string,         "sp_StringScanner_rest"
  native_method :rest_size,  [], :int,            "sp_StringScanner_rest_size"
  native_method :rest?,      [], :bool,           "sp_StringScanner_rest_p"
  native_method :terminate,  [], :self,           "sp_StringScanner_terminate"
  native_method :string,     [], :string,         "sp_StringScanner_string"
  native_method :string=,    [:string], :string,  "sp_StringScanner_string_set"
  native_method :concat,     [:string], :self,    "sp_StringScanner_concat"
  native_method :<<,         [:string], :self,    "sp_StringScanner_concat"
  native_method :pre_match,  [], :nstring,        "sp_StringScanner_pre_match"
  native_method :post_match, [], :nstring,        "sp_StringScanner_post_match"
  native_method :reset,      [], :self,           "sp_StringScanner_reset"
  native_method :pointer,    [], :int,            "sp_StringScanner_pos"
  native_method :pointer=,   [:int], :int,        "sp_StringScanner_pos_set"
  native_method :bol?,       [], :bool,           "sp_StringScanner_bol_p"
  native_method :beginning_of_line?, [], :bool,   "sp_StringScanner_bol_p"
  native_method :size,       [], :any,            "sp_StringScanner_size"
  native_method :fixed_anchor?, [], :bool,        "sp_StringScanner_fixed_anchor_p"

  # A StringScanner reads the String it is given, not a copy: a change to it
  # shows in the next scan, #<< appends to it, and #string answers it (see
  # stringio.rb for the declaration).
  native_share "new",      [:string],       "keeps",   "sp_StringScanner_new_h"
  native_share "new",      [:string, :any], "keeps",   "sp_StringScanner_new_opt_h"
  native_share "string",   [],              "answers", "sp_StringScanner_string_h"
  native_share "string=",  [:string],       "keeps",   "sp_StringScanner_string_set_h"
end

class StringScanner
  Version = "3.1.6"
  Id = "$Id$"

  # CRuby's answer to "is this the C version": the class itself
  def self.must_C_version = self

  # scan_full / search_full: the general forms CRuby's scan, skip, check and
  # match? (and their _until kin) are made of -- whether the scan pointer
  # advances, and whether the answer is the matched String or its length
  def scan_full(pattern, advance_pointer_p, return_string_p)
    if advance_pointer_p
      return_string_p ? scan(pattern) : skip(pattern)
    else
      return_string_p ? check(pattern) : match?(pattern)
    end
  end

  def search_full(pattern, advance_pointer_p, return_string_p)
    if advance_pointer_p
      return_string_p ? scan_until(pattern) : skip_until(pattern)
    else
      return_string_p ? check_until(pattern) : exist?(pattern)
    end
  end

  # scan_integer(base: 10 | 16): the Integer literal at the scan pointer
  # (an optional sign, digits; base 16 an optional 0x), or nil
  def scan_integer(base: 10)
    if base == 10
      s = scan(/[+-]?\d+/)
    elsif base == 16
      s = scan(/[+-]?(?:0x)?[0-9a-fA-F]+/)
    else
      raise ArgumentError, "Unsupported integer base: #{base.inspect}, expected 10 or 16"
    end
    s && s.to_i(base)
  end

  # CRuby's form: position/size, up to five bytes either side, "fin" at the
  # end, under the class's name (a subclass's own)
  def inspect
    cn = self.class.name
    return "#<#{cn} fin>" if eos?
    str = string.b   # the previews dump bytes ("\xC3\xA9"), as CRuby's do
    len = str.bytesize
    after = len - pos > 5 ? str.byteslice(pos, 5) + "..." : str.byteslice(pos, len - pos)
    if pos == 0
      "#<#{cn} #{pos}/#{len} @ #{after.dump}>"
    else
      before = pos > 5 ? "..." + str.byteslice(pos - 5, 5) : str.byteslice(0, pos)
      "#<#{cn} #{pos}/#{len} #{before.dump} @ #{after.dump}>"
    end
  end
end
