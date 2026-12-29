#!/usr/bin/env ruby
# frozen_string_literal: true
#
# Generates lib/spinel_rt_responds_generated.h: the respond_to? reflection
# arrays for boxed core classes and modules, combining src/builtin_ops.c's
# bop_rows[] with CRuby's generated src/core_class_methods.inc and
# src/core_singleton_methods.inc.
#
#   ruby tools/gen_respond_to_tables.rb > lib/spinel_rt_responds_generated.h
#
# The sources it reads are UTF-8 whatever the locale: under LC_ALL=C (a bare
# container) Ruby read them as US-ASCII and the build stopped at the first
# non-ASCII byte (#9190).
Encoding.default_external = Encoding::UTF_8
require_relative "builtin_row_gen"

module GenRespondToTables
  ROOT = File.expand_path("..", __dir__)
  # bop_rows families this generator builds per-class arrays for.
  FAMILIES = %w[Array Hash String Integer Float].freeze

  # Families in FAMILIES whose operators/methods missing from bop_rows
  # (e.g. Integer's << / >> / ** / pow and Float's ** / to_i) are also
  # seeded from src/core_class_methods.inc so sp_poly_cold.c needs no
  # hand-maintained numm[] or intm[] arrays.
  CORE_SEED_FAMILIES = %w[Integer Float].freeze

  # [family, name] pairs BuiltinRowGen.method_list reports that are not
  # actually true: BuiltinRowGen::FAMILIES attributes every TY_POLY row to
  # String (and Symbol), because most TY_POLY rows genuinely are String's
  # boxed face (capitalize, downcase, dump, swapcase, undump, upcase). The
  # 2-argument "pack" row under TY_POLY is Array#pack's buffer-argument
  # dispatch variant, not a String method -- CRuby: "".respond_to?(:pack)
  # is false. BuiltinRowGen's own use (probing call shapes on real
  # receivers) never hits this, since it never builds a String sample to
  # call "pack" on; this generator asks "is this really true of the
  # class," where the misattribution matters.
  FALSE_POSITIVE = { "String" => %w[pack] }.freeze

  # Universal base surfaces generated directly from src/core_class_methods.inc
  # (not subtracting Object/Kernel methods, because Object IS that surface).
  BASE_FAMILIES = {
    "BasicObject" => %w[BasicObject],
    "Object"      => %w[Kernel BasicObject],
  }.freeze

  # Core classes/modules whose boxed respond_to? arrays are generated directly
  # from CRuby's generated src/core_class_methods.inc (own public methods of
  # each listed class/module, plus any extras, minus shared tables and
  # CORE_EXCLUDES / CCU undefs).
  CORE_FAMILIES = {
    "Enumerable"       => [%w[Enumerable], %w[each size]],
    "Numeric"          => [%w[Numeric Comparable], []],
    "Range"            => [%w[Range], []],
    "Symbol"           => [%w[Symbol Comparable], []],
    "Proc"             => [%w[Proc], []],
    "Time"             => [%w[Time Comparable], []],
    "Method"           => [%w[Method], []],
    "UnboundMethod"    => [%w[UnboundMethod], []],
    "Regexp"           => [%w[Regexp], []],
    "MatchData"        => [%w[MatchData], []],
    "Complex"          => [%w[Complex Numeric], []],
    "Rational"         => [%w[Rational Numeric Comparable], []],
    "NilClass"         => [%w[NilClass], []],
    "TrueClass"        => [%w[TrueClass], []],
    "Enumerator"       => [%w[Enumerator], []],
    "Enumerator_Chain" => [%w[Enumerator], []],
    "Enumerator_ArithmeticSequence" => [%w[Enumerator::ArithmeticSequence Enumerator], []],
    "Exception"        => [%w[Exception], []],
  }.freeze

  # Methods present in CRuby's core_class_methods.inc that Spinel deliberately
  # refuses at compile time, does not yet dispatch on boxed receivers, or that
  # a subclass undefines in CRuby:
  # - Proc#ruby2_keywords: refused at compile time (see src/call_plan.c)
  # - Numeric#singleton_method_added: raises TypeError on Numeric subclasses;
  #   excluded on boxed Complex/Rational to match existing respond_to? surface
  # - Rational#step: left out until boxed dispatch supports it
  # - Enumerator#+: boxed Enumerator does not run it yet
  # - Enumerator::Chain / Enumerator::Product: CRuby also undefines next,
  #   next_values, peek, peek_values, and feed
  # - Enumerator::ArithmeticSequence: its own methods and Enumerator's, but +
  #   and step (left out until boxed dispatch has it)
  CORE_EXCLUDES = {
    "Proc"             => %w[ruby2_keywords],
    "Complex"          => %w[singleton_method_added],
    "Rational"         => %w[singleton_method_added step],
    "Enumerator"       => %w[+],
    "Enumerator_Chain" => %w[+ feed with_object next next_values peek peek_values],
    "Enumerator_ArithmeticSequence" => %w[+ step],
  }.freeze

  # Which of the shared generated arrays sp_poly_responds_builtin_ex already
  # ORs in alongside each class's generated array -- Object (uni) unconditionally
  # for every class (checked once, before any class dispatch), Enumerable
  # additionally for Array, Hash, Range, Enumerator, and Enumerator::Chain/Product,
  # and Numeric additionally for Integer and Float. A name already covered by one
  # of these must not be duplicated into the per-class generated array.
  SHARED_ARRAYS = {
    "Array"            => %w[uni enumm],
    "Hash"             => %w[uni enumm],
    "String"           => %w[uni],
    "Integer"          => %w[uni numeric],
    "Float"            => %w[uni numeric],
    "Range"            => %w[uni enumm],
    "Enumerator"       => %w[uni enumm],
    "Enumerator_Chain" => %w[uni enumm],
    "Enumerator_ArithmeticSequence" => %w[uni enumm],
  }.freeze

  # bop_rows families that dispatch to Range's cn=="Range" arm at runtime
  # (TY_RANGE, TY_FLOAT_RANGE, TY_STR_RANGE -- three BuiltinRowGen families
  # because the sample receivers differ, but one C-level class name, so a
  # row registered under any of the three must be covered the same way).
  RANGE_FAMILIES = ["Range", "Range(Float)", "Range(String)"].freeze

  # bop_rows registers these under TY_FLOAT_RANGE/TY_STR_RANGE as
  # raise-stubs (sp_frange_iter_raise/equivalent) so a float/string Range
  # gives a sensible error if called with an Array-shaped method instead
  # of silently falling through -- not real Range methods: CRuby
  # (1..5).respond_to?(:reverse) is false, same shape as String's "pack"
  # false positive above.
  RANGE_FALSE_POSITIVE = %w[reverse join index].freeze

  # BuiltinRowGen::FAMILIES attributes every TY_POLY row to String (and
  # Symbol), same misattribution FALSE_POSITIVE["String"] above excludes
  # "pack" from -- "dump"/"undump" and the other boxed String transforms
  # below are real String methods, not Symbol's (CRuby:
  # :sym.respond_to?(:dump) is false), and "pack" isn't a String or Symbol
  # method at all (it's Array#pack's row).
  SYMBOL_FALSE_POSITIVE = %w[dump undump pack b scrub encode strip lstrip rstrip
                             chomp chop to_str].freeze

  class GenError < StandardError; end

  module_function

  def core_public_methods(ccm_text)
    own = Hash.new { |h, k| h[k] = [] }
    ccm_text.scan(/CCM\("([^"]+)",\s*"([^"]+)",\s*1\)/) { |cls, m| own[cls] << m }
    own
  end

  def core_undef_methods(ccm_text)
    und = Hash.new { |h, k| h[k] = [] }
    ccm_text.scan(/CCU\("([^"]+)",\s*"([^"]+)"\)/) { |cls, m| und[cls] << m }
    und
  end

  # rt_header_text: lib/sp_poly_cold.c's current text, read once by the
  # caller to inspect Exception's subclass-gated if-chain. BASE_FAMILIES and
  # CORE_FAMILIES are generated from src/core_class_methods.inc (respecting
  # CCU undefs); FAMILIES are generated from src/builtin_ops.c's bop_rows[]
  # (plus core_class_methods.inc for CORE_SEED_FAMILIES).
  def generate(rt_header_text, ccm_text = File.read(File.join(ROOT, "src/core_class_methods.inc")),
               csm_text = File.read(File.join(ROOT, "src/core_singleton_methods.inc")))
    core_own = core_public_methods(ccm_text)
    core_und = core_undef_methods(ccm_text)

    base_by_family = BASE_FAMILIES.to_h do |family, classes|
      [family, classes.flat_map { |c| core_own.fetch(c, []) }.sort.uniq]
    end
    uni = base_by_family.fetch("Object")

    shared_arrays = { "uni" => uni }
    core_by_family = {}
    CORE_FAMILIES.each do |family, (classes, extras)|
      excl = CORE_EXCLUDES.fetch(family, []) + core_und.fetch(classes.first, [])
      shared = SHARED_ARRAYS.fetch(family, %w[uni]).flat_map { |a| shared_arrays.fetch(a) }
      names = (classes.flat_map { |c| core_own.fetch(c, []) } + extras - shared - excl).sort.uniq
      core_by_family[family] = names
      shared_arrays["enumm"] = names if family == "Enumerable"
      shared_arrays["numeric"] = names if family == "Numeric"
    end

    enumm = core_by_family.fetch("Enumerable")
    check_proc_coverage(uni, core_by_family.fetch("Proc"))
    check_range_coverage(uni, enumm, core_by_family.fetch("Range"))
    check_symbol_coverage(uni, core_by_family.fetch("Symbol"))
    check_exception_coverage(uni, core_by_family.fetch("Exception"), exception_gated_names(rt_header_text))

    names_by_family = FAMILIES.to_h { |f| [f, []] }
    CORE_SEED_FAMILIES.each do |family|
      shared = SHARED_ARRAYS.fetch(family).flat_map { |a| shared_arrays.fetch(a) }
      names_by_family[family].concat(core_own.fetch(family, []) - shared)
    end
    BuiltinRowGen.method_list.each do |family, name|
      next unless names_by_family.key?(family)
      next if BuiltinRowGen::INTERNAL_NAME.match?(name)
      next if FALSE_POSITIVE.fetch(family, []).include?(name)
      next if SHARED_ARRAYS.fetch(family).any? { |a| shared_arrays.fetch(a).include?(name) }
      names_by_family[family] << name
    end
    names_by_family.each_value { |names| names.sort!.uniq! }
    "#ifdef SP_CORE_METHODS\n" + render_instance_methods(ccm_text) + "#else\n" +
      render(base_by_family.merge(names_by_family).merge(core_by_family)) + render_class_side(csm_text) + "#endif\n"
  end

  # method_defined? needs all visibilities and where lookup stops. Store
  # each class's own entries once. An undef (zero) stops the ancestor walk.
  def render_instance_methods(text)
    own = Hash.new { |h, cls| h[cls] = [] }
    text.scan(/CCM\("([^"]+)", "([^"]+)", ([124])\)/) { |cls, name, vis| own[cls] << [name, vis] }
    core_undef_methods(text).each { |cls, names| names.each { |m| own[cls] << [m, 0] } }
    chains = text.scan(/CCA\("([^"]+)", "([^"]+)"\)/).sort
    index = chains.map(&:first).each_with_index.to_h
    methods = []
    ancestors = []
    classes = chains.map do |cls, chain|
      first = methods.size
      methods.concat(own[cls].sort)
      start = ancestors.size
      ancestors.concat(chain.split.map { |c| index.fetch(c) })
      "  { #{cls.dump}, #{first}, #{methods.size}, #{start}, #{ancestors.size} },\n"
    end
    out = +"static const struct { const char *name; int vis; } sp_core_methods[] = {\n"
    methods.each { |name, vis| out << "  { #{name.dump}, #{vis} },\n" }
    out << "};\nstatic const int sp_core_ancestors[] = { #{ancestors.join(', ')} };\n"
    out << "static const struct { const char *name; int first, end, chain, limit; } sp_core_classes[] = {\n"
    out << classes.join << "};\n"
  end

  # Each core class's or module's public methods as a value, beyond Class's
  # or Module's (src/core_singleton_methods.inc, the "Class#" and "Module#"
  # rows left out): pairs of the class's name and the method's
  def render_class_side(csm_text)
    all = csm_text.scan(/CSM\("([^"]+)",\s*"((?:[^"\\]|\\.)*)"\)/)
    rows = all.reject { |cls, _| cls.end_with?("#") }
    out = +"/* the core classes' and modules' own methods as values: name, method pairs */\n"
    out << "static const char *const sp_gen_responds_class_side[] = {\n"
    rows.sort.uniq.each { |cls, m| out << "  #{cls.inspect}, \"#{m}\",\n" }
    out << "  NULL\n};\n"
    # every class's and every module's public methods as a value
    { "Class#" => "class_univ", "Module#" => "module_univ" }.each do |key, const|
      out << "static const char *const sp_gen_responds_#{const}[] = {\n"
      all.select { |cls, _| cls == key }.map(&:last).sort.uniq.each { |m| out << "  \"#{m}\",\n" }
      out << "  NULL\n};\n"
    end
    out << render_class_undef(File.read(File.join(ROOT, "src/builtin_method_tables.inc")))
  end

  # The methods a core class's singleton undefines (Integer.new, Rational.allocate),
  # from src/builtin_method_tables.inc's _su arrays: name, method pairs
  def render_class_undef(bmt_text)
    names = {}
    bmt_text.scan(/^  \{ "([^"]+)", .*?\b(bmt_\w+_su)\b/) { |cls, arr| names[arr] = cls }
    pairs = []
    bmt_text.scan(/static const char \*const (bmt_\w+_su)\[\] = \{([^}]*)\}/) do |arr, body|
      cls = names[arr] or raise GenError, "#{arr} has no row in src/builtin_method_tables.inc"
      body.scan(/"([^"]*)"/).flatten.each { |m| pairs << [cls, m] }
    end
    out = +"/* the methods a core class's singleton undefines: name, method pairs */\n"
    out << "static const char *const sp_gen_responds_class_undef[] = {\n"
    pairs.sort.uniq.each { |cls, m| out << "  #{cls.inspect}, #{m.inspect},\n" }
    out << "  NULL\n};\n"
  end

  # Every TY_PROC row bop_rows registers, minus the ones Object (uni) already
  # covers, must be covered by the generated Proc table -- otherwise bop_rows
  # grew a Proc method that core_class_methods.inc / CORE_FAMILIES missed.
  def check_proc_coverage(uni, procm)
    proc_rows = BuiltinRowGen.method_list
                             .select { |family, _| family == "Proc" }
                             .map(&:last)
                             .reject { |name| BuiltinRowGen::INTERNAL_NAME.match?(name) }
                             .uniq
    missing = proc_rows - uni - procm
    return if missing.empty?

    raise GenError,
          "bop_rows now has Proc method(s) sp_gen_responds_proc[]/sp_gen_responds_object[] " \
          "don't cover: #{missing.join(", ")}."
  end

  # Every bop_rows row under any RANGE_FAMILIES family, minus what Object/
  # Enumerable already cover, must be covered by the generated Range table --
  # otherwise bop_rows grew a Range method that core_class_methods.inc missed.
  def check_range_coverage(uni, enumm, rngm)
    range_rows = BuiltinRowGen.method_list
                              .select { |family, _| RANGE_FAMILIES.include?(family) }
                              .map(&:last)
                              .reject { |name| BuiltinRowGen::INTERNAL_NAME.match?(name) }
                              .uniq
    missing = range_rows - uni - enumm - rngm - RANGE_FALSE_POSITIVE
    return if missing.empty?

    raise GenError,
          "bop_rows now has Range method(s) sp_gen_responds_range[]/sp_gen_responds_enumerable[]/" \
          "sp_gen_responds_object[] don't cover: #{missing.join(", ")}."
  end

  # Every bop_rows row under the Symbol family, minus what Object already
  # covers, must be covered by the generated Symbol table.
  def check_symbol_coverage(uni, symm)
    symbol_rows = BuiltinRowGen.method_list
                               .select { |family, _| family == "Symbol" }
                               .map(&:last)
                               .reject { |name| BuiltinRowGen::INTERNAL_NAME.match?(name) }
                               .uniq
    missing = symbol_rows - uni - symm - SYMBOL_FALSE_POSITIVE
    return if missing.empty?

    raise GenError,
          "bop_rows now has Symbol method(s) sp_gen_responds_symbol[]/sp_gen_responds_object[] " \
          "don't cover: #{missing.join(", ")}."
  end

  # Every bop_rows row under the Exception family, minus what Object/Exception
  # already cover, must be one of the subclass-gating if-chain's literal names
  # (exception_gated_names). bop_rows has no owning-subclass field for these
  # (key, receiver, errno, ...), so sp_poly_responds_builtin_ex gates each by
  # hand with sp_exc_is_a.
  def check_exception_coverage(uni, excm, gated)
    exc_rows = BuiltinRowGen.method_list
                            .select { |family, _| family == "Exception" }
                            .map(&:last)
                            .reject { |name| BuiltinRowGen::INTERNAL_NAME.match?(name) }
                            .uniq
    missing = exc_rows - uni - excm - gated
    return if missing.empty?

    raise GenError,
          "bop_rows now has Exception method(s) sp_gen_responds_exception[]/the subclass-gating " \
          "if-chain/sp_gen_responds_object[] don't cover: #{missing.join(", ")}. " \
          "Add them to src/core_class_methods.inc (if every exception has it) or the if-chain " \
          "(if only one subclass does)."
  end

  # The strcmp(m, "...") literals inside sp_poly_responds_builtin_ex's
  # Exception arm, bounded by its SP_BUILTIN_EXCEPTION check and its
  # trailing `return 0;` -- the per-subclass accessor gate bop_rows cannot
  # express itself, so it is a C if-chain rather than an array literal.
  def exception_gated_names(text)
    start = text.index("v.cls_id == SP_BUILTIN_EXCEPTION") or
      raise GenError, "no Exception arm found in lib/sp_poly_cold.c (sp_poly_responds_builtin_ex changed shape?)"
    stop = text.index(/return 0;\s*\}/, start) or
      raise GenError, "Exception arm in lib/sp_poly_cold.c has no closing `return 0; }`"
    text[start...stop].scan(/strcmp\(m, "([^"]+)"\)/).flatten.uniq
  end

  def render(names_by_family)
    out = +"/* Generated by tools/gen_respond_to_tables.rb from src/builtin_ops.c's\n" \
          " * bop_rows[] and src/core_class_methods.inc. Do not edit by hand --\n" \
          " * regenerate via Makefile.\n" \
          " */\n"
    (BASE_FAMILIES.keys + FAMILIES + CORE_FAMILIES.keys).each do |family|
      const = "sp_gen_responds_#{family.downcase}"
      out << "static const char *const #{const}[] = {\n"
      names_by_family.fetch(family).each { |n| out << "  #{n.inspect},\n" }
      out << "  NULL\n};\n"
    end
    out
  end
end

if $PROGRAM_NAME == __FILE__
  rt_header = File.read(File.join(GenRespondToTables::ROOT, "lib/sp_poly_cold.c"))
  puts GenRespondToTables.generate(rt_header)
end
