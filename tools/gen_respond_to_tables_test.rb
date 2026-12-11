#!/usr/bin/env ruby
# frozen_string_literal: true
require_relative "gen_respond_to_tables"

ROOT = File.expand_path("..", __dir__)
RT_HEADER = File.read(File.join(ROOT, "lib/sp_poly_cold.c"))

checks = 0

# Each of the five target classes' generated array is non-empty and
# NULL-terminated, and contains a name real bop_rows registers for it.
{
  "Array" => "uniq!", "Hash" => "transform_keys!", "String" => "delete_prefix!",
  "Integer" => "digits", "Float" => "next_float",
}.each do |family, must_have|
  out = GenRespondToTables.generate(RT_HEADER)
  const = "sp_gen_responds_#{family.downcase}"
  abort "missing array #{const}" unless out.include?("#{const}[]")
  body = out[/#{const}\[\] = \{(.*?)\};/m, 1] or abort "could not extract #{const}'s body"
  abort "#{const} is empty" if body.strip == "NULL,"
  abort "#{const} is missing \"#{must_have}\"" unless body.include?("\"#{must_have}\"")
  abort "#{const} is not NULL-terminated" unless body.strip.end_with?("NULL,") || body.strip.end_with?("NULL")
  checks += 1
end

# The internal-name filter actually excludes __bivar_get-shaped names:
# BOP_IVAR_LESS rows are attributed to both Integer and String by
# BuiltinRowGen::FAMILIES, so Integer's array must not contain it.
out = GenRespondToTables.generate(RT_HEADER)
integer_body = out[/sp_gen_responds_integer\[\] = \{(.*?)\};/m, 1]
abort "internal name leaked into Integer's array" if integer_body.include?('"__bivar_get"')
checks += 1

# "pack"'s TY_POLY row in bop_rows is Array#pack's 2-arg buffer-argument
# dispatch variant, not a String method -- BuiltinRowGen::FAMILIES
# attributes every TY_POLY row to String (and Symbol) because most TY_POLY
# rows genuinely are String's boxed face (capitalize, downcase, dump,
# swapcase, undump, upcase), but this one isn't. CRuby: "".respond_to?(:pack)
# is false.
out = GenRespondToTables.generate(RT_HEADER)
string_body = out[/sp_gen_responds_string\[\] = \{(.*?)\};/m, 1]
abort "false positive: \"pack\" leaked into String's array (Array#pack's " \
      "buffer-argument TY_POLY row, not a real String method)" if string_body.include?('"pack"')
checks += 1

# Dedup against the shared generated arrays sp_poly_responds_builtin_ex
# already ORs in: Object (every class), Enumerable (Array/Hash/Range/
# Enumerator/Enumerator_Chain), Numeric (Integer/Float). A name already
# covered there must not also be duplicated into the per-class array.
out = GenRespondToTables.generate(RT_HEADER)
array_body = out[/sp_gen_responds_array\[\] = \{(.*?)\};/m, 1]
abort "\"each\" (in Enumerable) was not deduped out of Array's array" if array_body.include?('"each"')
abort "\"clone\" (in Object) was not deduped out of Array's array" if array_body.include?('"clone"')
abort "\"uniq!\" (real Array-only name) was wrongly deduped away" unless array_body.include?('"uniq!"')

basic_body = out[/sp_gen_responds_basicobject\[\] = \{(.*?)\};/m, 1] or abort "missing BasicObject"
%w[== != ! equal? instance_eval instance_exec __send__ __id__].each do |m|
  abort "BasicObject missing #{m.inspect}" unless basic_body.include?("\"#{m}\"")
end
abort "BasicObject should not contain Object#to_s" if basic_body.include?('"to_s"')

obj_body = out[/sp_gen_responds_object\[\] = \{(.*?)\};/m, 1] or abort "missing Object"
%w[to_s inspect class clone equal? __send__ respond_to?].each do |m|
  abort "Object missing #{m.inspect}" unless obj_body.include?("\"#{m}\"")
end

num_body = out[/sp_gen_responds_numeric\[\] = \{(.*?)\};/m, 1] or abort "missing Numeric"
%w[abs round ceil floor truncate between? clamp coerce nonzero?].each do |m|
  abort "Numeric missing #{m.inspect}" unless num_body.include?("\"#{m}\"")
end
abort "\"clone\" (in Object) was not deduped out of Numeric's array" if num_body.include?('"clone"')

integer_body2 = out[/sp_gen_responds_integer\[\] = \{(.*?)\};/m, 1]
abort "\"round\" (in Numeric) was not deduped out of Integer's array" if integer_body2.include?('"round"')
%w[digits & << >> ^ pow | ~ **].each do |m|
  abort "Integer missing #{m.inspect}" unless integer_body2.include?("\"#{m}\"")
end

float_body = out[/sp_gen_responds_float\[\] = \{(.*?)\};/m, 1]
abort "\"round\" (in Numeric) was not deduped out of Float's array" if float_body.include?('"round"')
%w[next_float ** to_i].each do |m|
  abort "Float missing #{m.inspect}" unless float_body.include?("\"#{m}\"")
end

range_body = out[/sp_gen_responds_range\[\] = \{(.*?)\};/m, 1] or abort "missing Range"
%w[% begin bsearch cover? end exclude_end? last overlap? step].each do |m|
  abort "Range missing #{m.inspect}" unless range_body.include?("\"#{m}\"")
end
abort "\"each\" (in Enumerable) was not deduped out of Range's array" if range_body.include?('"each"')
abort "\"===\" (in Object) was not deduped out of Range's array" if range_body.include?('"==="')
%w[reverse join index].each do |m|
  abort "false positive #{m.inspect} leaked into Range's array" if range_body.include?("\"#{m}\"")
end

enumr_body = out[/sp_gen_responds_enumerator\[\] = \{(.*?)\};/m, 1] or abort "missing Enumerator"
%w[next next_values peek peek_values rewind with_index].each do |m|
  abort "Enumerator missing #{m.inspect}" unless enumr_body.include?("\"#{m}\"")
end
%w[+ feed with_object each].each do |m|
  abort "excluded/shared #{m.inspect} leaked into Enumerator's array" if enumr_body.include?("\"#{m}\"")
end

enumc_body = out[/sp_gen_responds_enumerator_chain\[\] = \{(.*?)\};/m, 1] or abort "missing Enumerator_Chain"
%w[rewind with_index].each do |m|
  abort "Enumerator_Chain missing #{m.inspect}" unless enumc_body.include?("\"#{m}\"")
end
%w[next next_values peek peek_values feed + with_object each].each do |m|
  abort "excluded/shared #{m.inspect} leaked into Enumerator_Chain's array" if enumc_body.include?("\"#{m}\"")
end

exc_body = out[/sp_gen_responds_exception\[\] = \{(.*?)\};/m, 1] or abort "missing Exception"
%w[backtrace backtrace_locations cause detailed_message exception full_message message set_backtrace].each do |m|
  abort "Exception missing #{m.inspect}" unless exc_body.include?("\"#{m}\"")
end
abort "\"to_s\" (in Object) was not deduped out of Exception's array" if exc_body.include?('"to_s"')
%w[key errno receiver].each do |m|
  abort "subclass-gated #{m.inspect} leaked into Exception's array" if exc_body.include?("\"#{m}\"")
end

proc_body = out[/sp_gen_responds_proc\[\] = \{(.*?)\};/m, 1]
abort "refused method \"ruby2_keywords\" leaked into Proc's array" if proc_body.include?('"ruby2_keywords"')
cpx_body = out[/sp_gen_responds_complex\[\] = \{(.*?)\};/m, 1]
abort "CCU-undef'd \"ceil\" leaked into Complex's array" if cpx_body.include?('"ceil"')
abort "Complex missing \"polar\"" unless cpx_body.include?('"polar"')
rat_body = out[/sp_gen_responds_rational\[\] = \{(.*?)\};/m, 1]
abort "excluded \"step\" leaked into Rational's array" if rat_body.include?('"step"')
abort "Rational missing \"numerator\"" unless rat_body.include?('"numerator"')
{
  "Method" => "unbind", "UnboundMethod" => "bind_call", "Regexp" => "casefold?",
  "MatchData" => "byteoffset", "NilClass" => "rationalize", "TrueClass" => "^",
}.each do |fam, must|
  b = out[/sp_gen_responds_#{fam.downcase}\[\] = \{(.*?)\};/m, 1] or abort "missing #{fam}"
  abort "#{fam} missing #{must.inspect}" unless b.include?("\"#{must}\"")
end
checks += 1

# The Proc self-check actually fires: stub method_list with a Proc name
# that is in neither procm nor uni, and confirm GenRespondToTables raises.
module BuiltinRowGen
  class << self
    alias_method :real_method_list, :method_list
    def method_list
      real_method_list + [["Proc", "__bogus_method_not_real__"]]
    end
  end
end
begin
  GenRespondToTables.generate(RT_HEADER)
  abort "the Proc self-check did not fire for an uncovered name"
rescue GenRespondToTables::GenError => e
  abort "wrong error message: #{e.message}" unless e.message.include?("__bogus_method_not_real__")
  checks += 1
end

# The Range self-check fires for a name under any of the three Range
# bop_rows families (Range, Range(Float), Range(String) -- all three
# dispatch to the same cn=="Range" arm at runtime, so all three must be
# covered by rngm[]/enumm[]/uni[]).
module BuiltinRowGen
  class << self
    def method_list
      real_method_list + [["Range(Float)", "__bogus_range_method__"]]
    end
  end
end
begin
  GenRespondToTables.generate(RT_HEADER)
  abort "the Range self-check did not fire for an uncovered name"
rescue GenRespondToTables::GenError => e
  abort "wrong error message: #{e.message}" unless e.message.include?("__bogus_range_method__")
  checks += 1
end

# The Symbol self-check fires for a name not in symm[]/uni[].
module BuiltinRowGen
  class << self
    def method_list
      real_method_list + [["Symbol", "__bogus_symbol_method__"]]
    end
  end
end
begin
  GenRespondToTables.generate(RT_HEADER)
  abort "the Symbol self-check did not fire for an uncovered name"
rescue GenRespondToTables::GenError => e
  abort "wrong error message: #{e.message}" unless e.message.include?("__bogus_symbol_method__")
  checks += 1
end

# The Exception self-check fires for a name not in excm[], nor one of the
# subclass-gating if-chain's literal strcmp(m, "...") names, nor uni[].
module BuiltinRowGen
  class << self
    def method_list
      real_method_list + [["Exception", "__bogus_exception_method__"]]
    end
  end
end
begin
  GenRespondToTables.generate(RT_HEADER)
  abort "the Exception self-check did not fire for an uncovered name"
rescue GenRespondToTables::GenError => e
  abort "wrong error message: #{e.message}" unless e.message.include?("__bogus_exception_method__")
  checks += 1
end

puts "gen_respond_to_tables_test: #{checks} checks passed"
