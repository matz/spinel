# Boundary value probe: builtin operations on boundary values, CRuby against spinel.
#
#   ruby tools/boundary_probe.rb [-j N] [--mode default|promote|both] [--ops RE]
#                                [--family F,..] [--seed S] [--out DIR] [--timeout SEC] [--keep]
#
# The suite asks the builtins with the values its programs happen to hold;
# few of them sit where a machine word ends. The probe writes a case for
# every builtin operation of its table (OPS) applied to every value of its
# operands' sets: Integers at the edges of 31, 32, 62 and 64 bits and past
# them, Floats (signed zeros, NaN, the infinities, subnormals, 2**53 and
# 2**63), Strings (empty, multibyte, binary, numerals at the edges), Arrays
# and Hashes (empty, nested, holding boundary values), Ranges (empty,
# endless, beginless, exclusive, at the edges) and the indexes and counts
# given to them. The binary Integer operations also take RANDOM pairs drawn
# near the edges with a fixed seed (--seed), so a run is the same run.
#
# A case hands its operands through an identity method (`__a(v)`), which
# the compiler does not fold; the core Integer operations, the Float
# conversions and the walks are also written with literal operands (BOTH).
# The cases of one operation, form and operand kinds are a slot with
# identity methods of its own, and slots are packed BATCH cases to a
# program, each case a method that rescues Exception and prints `<id>:
# <answer>` or `<id>: E <class> | <message>`. A program is run under ruby
# (RUBY, or the ruby running the tool, with --enable-frozen-string-literal)
# and built (at spinel's default -O2) and run in each mode (`default` and
# `--int-overflow=promote`). A run that stops part way stopped in its first
# unanswered case; it is run again from the case after it. A case ruby does
# not answer (out of memory or time, or NoMemoryError) is left out. A program spinel refuses
# or does not build is split: the cases its diagnostics name are taken to
# carry it, else it is split in halves.
#
# A case that does not answer as ruby does is, by how it differs:
#   wrong-answer     spinel prints another value (or none where ruby raises)
#   wrong-exception  spinel raises where ruby does not, or another class
#   crash            the program dies or runs out of time at that case
#   build-failure    spinel fails, or its C does not compile
#   refused          spinel declines the case at compile time (not a wrong answer)
#   range            default mode only: a RangeError for an Integer past
#                    the machine word (docs/int-overflow.md), not a wrong answer
# Exception messages are not compared, only classes.
#
# The differences are grouped by mode, kind and operation; the first cases
# of a group are asked alone, and the first that still differs is the
# group's minimal program. Output, under DIR (default build/boundary-probe):
# summary.txt and <mode>/<kind>/<operation>.rb (the minimal program, the
# two answers in a comment) and .txt (every case of the group).
#
# A probe to run by hand, like operand_probe: not a gate, and not one of the
# tools make builds. Run it with the ruby whose answers spinel follows (4.0).
#
# Exit status: 0 no wrong answer, wrong exception, crash or build failure;
# 1 at least one; 4 the tool's own error.

require "fileutils"
require "rbconfig"
require "tmpdir"

module BoundaryProbe
  NAME = "boundary_probe".freeze
  KINDS = %w[wrong-answer wrong-exception crash build-failure refused range].freeze
  WRONG = %w[wrong-answer wrong-exception crash build-failure].freeze
  MODES = { "default" => [], "promote" => ["--int-overflow=promote"] }.freeze
  # cases in one program
  BATCH = 120
  # random near-edge pairs per binary Integer operation
  RANDOM = 8
  # cases of a group asked alone for its minimal program
  CONFIRM = 3
  # address space for one run: a case that asks for 2**62 bytes fails fast
  MEMORY = 4 << 30
  # a RangeError spinel raises for an Integer that leaves the word
  OVERFLOW = /overflow|out of Integer range|out of sp_int range|[Bb]ignum|too big/

  def self.ints(*vs) = vs.map { |v| [v.to_s, v.abs < 2**63 || v == -2**63 ? "fix" : "big"] }
  def self.lits(kind, *vs) = vs.map { |v| [v, kind] }

  E31 = 2**31
  E63 = 2**63
  SETS = {
    i: ints(0, 1, -1, 2, -2, 3, 7, 2**30 - 1, 2**30, E31 - 1, E31, -E31, -E31 - 1, 2**32 - 1, 2**32,
            2**62 - 1, 2**62, -2**62, 2**53 + 1, E63 - 1, -E63 + 1, -E63, E63, -E63 - 1, 2**64, -2**64, 2**128),
    ib: ints(0, 1, -1, E31, -E31, 2**62, E63 - 1, -E63, E63, -2**64),
    ir: ints(0, 1, -1, E31, E63 - 1, -E63, E63, -2**64),
    sh: ints(0, 1, -1, 31, 62, 63, 64, -63, -64, E63),
    ex: ints(0, 1, 2, -1, 31, 32, 62, 63, 64),
    pex: ints(2, 63, 64, -1),
    md: ints(7, E63 - 1, E63),
    dg: ints(-1, -19, -20, 1, 400),
    f: lits("f", "0.0", "-0.0", "1.0", "0.5", "1.5", "2.5", "-2.5", "Float::NAN",
            "Float::INFINITY", "-Float::INFINITY", "5.0e-324",
            "1.7976931348623157e+308", "9007199254740992.0",
            "9.223372036854775807e+18", "-9.223372036854775808e+18", "1.0e+19", "2147483648.0"),
    fr: lits("f", "0.0", "-0.0", "1.5", "Float::NAN", "Float::INFINITY", "-Float::INFINITY", "5.0e-324",
             "1.7976931348623157e+308", "9.223372036854775807e+18", "1.0e+19"),
    s: lits("s", '""', '"a"', '"abc"', '"héllo"', '"日本語"', '"\xFF\xFE".b', '"a\u0000b"', '"Zz9"'),
    sn: lits("s", '"0"', '"-0"', '"2147483648"', '"9223372036854775807"', '"9223372036854775808"',
             '"-9223372036854775808"', '"-9223372036854775809"', '"18446744073709551616"', '"0x7fffffffffffffff"',
             '"1_000"', '" 12 "', '"0b101"', '"1e400"', '"-1e400"', '"4.9e-324"', '"nan"', '"1.5e3x"', '""'),
    ix: ints(0, 1, 3, -1, -4, E31, -E31 - 1, E63 - 1, -E63, E63),
    len: ints(0, 1, -1, E63 - 1, E63),
    # the index of a call that also takes a length
    ix2: ints(0, 1, 3, -1, -4, E31, E63 - 1, -E63, E63),
    n: ints(-1, 0, 1, 2, 3, E31, E63 - 1, E63),
    rep: ints(0, 1, 2, -1, E63 - 1, E63),
    rg: lits("r", "(0..0)", "(0...0)", "(1..)", "(..1)", "(...-1)", "(-2..)", "(2..1)", "(0..-1)", "(5..)",
             "(1...9223372036854775807)", "(-9223372036854775808..)", "(9223372036854775807..)",
             "(0..9223372036854775808)", "(nil..nil)"),
    # the receivers of an index
    a2: lits("a", "[]", "[1, 2, 3]", "[nil]", "[[1, [2]], 3]", "[9223372036854775807, 1]", "[1.5, 9007199254740993]"),
    s2: lits("s", '""', '"abc"', '"héllo"', '"\xFF\xFE".b'),
    a: lits("a", "[]", "[1]", "[1, 2, 3]", "[nil]", "[[1, [2]], 3]", "[9223372036854775807, 1]",
            "[-9223372036854775808, -1]", "[4611686018427387904, 4611686018427387904]", "[1.5, 9007199254740993]",
            "[Float::NAN, 1.0]", "[0.0, -0.0]", '["b", "a"]', "[9223372036854775808, 1]"),
    h: lits("h", "{}", "{a: 1}", "{1 => {2 => 3}}", '{"k" => [1, 2]}',
            "{9223372036854775807 => 1, -9223372036854775808 => 2}", "{1.0 => :f, 1 => :i}",
            "{Float::NAN => 1}", "{0.0 => :z}", "{9223372036854775808 => :b}"),
    hk: lits("k", "1", "1.0", ":a", '"k"', "0", "-0.0", "Float::NAN", "9223372036854775807",
             "-9223372036854775808", "9223372036854775808", "nil", "2"),
    r: lits("r", "(1..0)", "(1...1)", "(1..)", "(..5)", "(...5)", "(1...5)",
            "(2147483647..2147483649)", "(9223372036854775805..9223372036854775807)",
            "(9223372036854775805...9223372036854775807)", "(9223372036854775806..)",
            "(-9223372036854775808..-9223372036854775806)", "(0..9223372036854775807)",
            "(-9223372036854775808..9223372036854775807)", "(9223372036854775806..9223372036854775808)",
            "(1.0..2.0)", "(1..2.5)", '("a".."c")'),
    rx: lits("x", "0", "1", "5", "-1", "9223372036854775807", "-9223372036854775808", "9223372036854775808",
             "2.5", "Float::NAN", "nil"),
    # [from, to] pairs whose walk crosses or stops at an edge
    walk: [["9223372036854775805", "9223372036854775807"], ["9223372036854775806", "9223372036854775808"],
           ["-9223372036854775806", "-9223372036854775808"], ["2147483646", "2147483649"],
           ["9223372036854775807", "9223372036854775806"], ["-9223372036854775807", "-9223372036854775809"]]
      .map { |f, t| ["#{f}, #{t}", "w"] },
    st: ints(1, 2, -1, 4611686018427387904, E63 - 1, -E63, E63),
    ws: lits("w", "0, 9223372036854775807", "-9223372036854775808, 9223372036854775807",
             "9223372036854775807, -9223372036854775808", "1, 9223372036854775807", "-1, -9223372036854775808"),
    size: ints(-1, 0, 3, 2**62, E63 - 1, E63),
    base: ints(2, 16, 36, 1, 37),
    # the edge families (string-edge, hash-edge, float-edge, symbol, struct)
    # Strings: empty, multibyte, invalid UTF-8, binary, very long, frozen and not
    sx: lits("s", '""', '"a"', '"héllo"', '"日本語"', '"\xE3\x81"', '"a\xFFb"', '"\xFF\xFE".b', '"é".b',
             '("ab" * 40000)', '"Zz"', '"abc".freeze', '(+"abc")'),
    # the receivers of a call that also takes a width or a length
    s3: lits("s", '""', '"abc"', '"héllo"', '"\xE3\x81"', '"\xFF\xFE".b'),
    ix3: ints(0, 1, -1, -2, 5, E31, -E31 - 1, 2**62, E63 - 1, -E63, E63, -2**64),
    ln3: ints(0, 2, -1, E63),
    wd: ints(-1, 0, 7, 70_000, 2**62, E63 - 1, E63),
    pad: lits("s", '" "', '"é"', '""', '"\xFF".b', '"ab"'),
    rp3: ints(0, 1, 3, -1, 70_000, 2**62, E63 - 1, E63),
    fmt: lits("s", '"%d"', '"%5.2f"', '"%-8s|"', '"%08.3e"', '"%x"', '"%c"', '"%s and %s"', '"%%"',
              '"%#o"', '"%+d"', '"%.0f"', '"%10.4s|"', '"%-+06d"'),
    farg: lits("x", "0", "-1", "18446744073709551616", "-0.0", "Float::NAN", "Float::INFINITY", "1.0e300",
               '"日本語"', "[1, 2]", "nil", "128512", '"\xFF".b', ":sym", "2.5"),
    ups: lits("s", '""', '"\x00\x01\x02\x03\x04\x05\x06\x07\x08"', '"\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF"',
              '"héllo"', '"AQID"', '"\x80\x80\x80\x01"', '"\xE3\x81"'),
    ufm: lits("s", '"C*"', '"c*"', '"n*"', '"N"', '"v"', '"V"', '"q<"', '"Q>"', '"U*"', '"w*"', '"m"', '"m0"',
              '"H*"', '"h*"', '"B*"', '"b*"', '"a3"', '"A*"', '"Z*"', '"x2C"', '"@3C"', '"C99"', '"e"', '"G"',
              '"s>*"', '"l<"'),
    pka: lits("a", "[0]", "[255]", "[256]", "[-1]", "[-129]", "[9223372036854775807]", "[9223372036854775808]",
              "[18446744073709551616]", "[1114111]", "[1114112]", "[1.5]", "[Float::NAN]", '["héllo"]', "[]", "[nil]"),
    pfm: lits("s", '"C"', '"c"', '"n"', '"N"', '"v"', '"q"', '"Q"', '"Q>"', '"U"', '"w"', '"m"', '"m0"',
              '"H*"', '"B*"', '"a3"', '"Z*"', '"e"', '"G"', '"s"'),
    ss: lits("s", '""', '"a"', '"z"', '"zz"', '"Zz"', '"a9"', '"9"', '"-9"', '"1.9"', '"az"', '"Az"', '"a-9"',
             '"あ"', '"\xFF".b', '"\xFF\xFF".b', '"\x7F"', '"ÿ"', '"<<koala>>"', '"***"', '"1.9.9"', '"Zz99"'),
    enc: lits("s", '"UTF-8"', '"BINARY"', '"US-ASCII"'),
    # Hashes: empty, ties, a default proc and value, compare_by_identity, huge, nested
    hx: lits("h", "{}", "{b: 1, a: 1, c: 0}", "{1 => 2, 2 => 1, 3 => 2}",
             "Hash.new { |h, k| h[k] = k.to_s * 2 }", "Hash.new(5).merge(x: 1)",
             "{}.compare_by_identity.merge!(1 => :a, 18446744073709551616 => :b, 1.0 => :c)",
             "(0...100000).to_h { |i| [i, -i] }", "{a: {b: {c: [1, {d: 2}]}}}",
             "{nil => 1, false => 2, [1] => 3}", "{Float::NAN => 1, 0.0 => 2, -0.0 => 3}"),
    hk2: lits("k", ":a", ":b", "1", "18446744073709551616", '"a"', "nil", "0.0", "-0.0", "Float::NAN", "99999", "[1]"),
    # Floats: signed zeros, NaN, the infinities, subnormals, 2**53+1, huge exponents
    fe: lits("f", "0.0", "-0.0", "Float::NAN", "Float::INFINITY", "-Float::INFINITY", "5.0e-324", "-5.0e-324",
             "2.225073858507201e-308", "2.2250738585072014e-308", "1.0e-310", "9007199254740993.0",
             "9007199254740995.0", "4503599627370496.5", "1.7976931348623157e+308", "-1.0e+308", "1.0e+22",
             "1.0e+23", "123.456", "0.1", "-2.5", "0.5", "1.0e-7", "1.0e+16", "9.223372036854775807e+18",
             "-9.223372036854775808e+18", "1.8446744073709552e+19"),
    fd: ints(-400, -20, -1, 0, 1, 15, 17, 400, E31, E63),
    fy: lits("f", "0.0", "-0.0", "1.0", "-3.0", "0.1", "Float::NAN", "Float::INFINITY", "5.0e-324"),
    fyi: ints(0, 1, -7, 2**53 + 1, E63),
    pw: lits("x", "0", "1", "2", "-1", "0.5", "-0.5", "9007199254740993", "1024", "-1075", "Float::INFINITY",
             "Float::NAN", "(1 / 3.0)"),
    # Symbols
    sy: lits("y", ":a", ':""', ':"日本"', ":a?", ":+", ":[]", ':"foo bar"', ":Zz", ":az", ":zz", ':"9"',
             ":to_s", ":succ", ":-@", ":nope", ":size", ":abs"),
    # the Symbols of a to_proc and of a call with a second operand: an opaque
    # Symbol's to_proc is a send of any method, and costs C at each case
    sp: lits("y", ":to_s", ":succ", ":-@", ":+", ":nope"),
    sy2: lits("y", ":a", ':""', ':"日本"', ":zz", ":+", ":nope"),
    # Structs (PRELUDE): positional, keyword_init, same members another class, keywords to a positional one
    sv: [["PS2.new(1, 2)", "t2"], ["PS2.new(1)", "t2"], ["PS2.new", "t2"], ["PS2.new(18446744073709551616, -0.0)", "t2"],
         ["PS2.new(Float::NAN, nil)", "t2"], ["PS2.new([1], {a: 1})", "t2"], ["PSK.new(a: 1, b: 2)", "tk"],
         ["PSK.new(a: 1)", "tk"], ["PSK.new", "tk"], ["PSN.new(a: 1, b: 2)", "tn"], ["PS3.new(1, 2)", "t3"]],
    sx2: lits("x", "0", "-1", "2", "-3", ":x", '"y"', ":z", "18446744073709551616", "nil"),
    snew: lits("x", "PS2.new(1, 2, 3)", "PSK.new(1, 2)", "PSK.new(c: 1)", "PSK.new(a: 1, b: 2, c: 3)",
               "PSN.new(1, b: 2)", "PS2.new(x: 1, y: 2)", "PSK.new({a: 1})", "PS2[1, 2]", "PSK[a: 1]")
  }.freeze

  # The classes the struct cases name, written at the head of a program
  # that names them.
  PRELUDE = { "PS2" => "PS2 = Struct.new(:x, :y)", "PS3" => "PS3 = Struct.new(:x, :y)",
              "PSK" => "PSK = Struct.new(:a, :b, keyword_init: true)", "PSN" => "PSN = Struct.new(:a, :b)" }.freeze
  def self.prelude(exprs) = PRELUDE.select { |k, _| exprs.any? { |e| e.match?(/\b#{k}\b/) } }.values

  # [name, operand sets, template, forms]: %a, %b, %c are the operands; an
  # op asked in both forms names BOTH, the others go through the identity
  # method only.
  BOTH = %w[lit opaque].freeze
  CMP = "[%a <=> %b, %a == %b, %a < %b, %a <= %b, %a > %b, %a >= %b]".freeze
  INT2 = %w[+ - * / %].map { |o| ["Integer##{o}", %i[ib ir], "%a #{o} %b", BOTH] } +
         [["Integer#**", %i[ib ex], "%a ** %b", BOTH], ["Integer#<<", %i[ib sh], "%a << %b", BOTH],
          ["Integer#>>", %i[ib sh], "%a >> %b", BOTH], ["Integer#divmod", %i[ib ir], "%a.divmod(%b)"],
          ["Integer comparisons", %i[ib ir], CMP], ["Integer#& | ^", %i[ib ir], "[%a & %b, %a | %b, %a ^ %b]"],
          ["Integer#pow/2", %i[ib pex md], "%a.pow(%b, %c)"], ["Integer#[]", %i[ib sh], "%a[%b]"]] +
         %w[div remainder fdiv gcd ceildiv].map { |m| ["Integer##{m}", %i[ib ir], "%a.#{m}(%b)"] }
  INT1 = [["Integer#-@", %i[i], "-%a", BOTH], ["Integer#abs", %i[i], "%a.abs", BOTH], ["Integer#~", %i[i], "~%a"]] +
         %w[pred succ to_s to_f bit_length even? size digits chr ord to_r].map { |m| ["Integer##{m}", %i[i], "%a.#{m}"] } +
         [["Integer.sqrt", %i[i], "Integer.sqrt(%a)"], ["Integer#to_s/1", %i[i base], "%a.to_s(%b)"],
          ["Integer#digits/1", %i[i base], "%a.digits(%b)"]] +
         %w[round floor].map { |m| ["Integer##{m}/1", %i[i dg], "%a.#{m}(%b)"] }
  FLOAT2 = %w[+ - * / % **].map { |o| ["Float##{o}", %i[fr fr], "%a #{o} %b"] } +
           [["Float comparisons", %i[fr fr], CMP]] +
           %w[divmod fdiv eql?].map { |m| ["Float##{m}", %i[fr fr], "%a.#{m}(%b)"] }
  MIXED = %w[+ - * /].flat_map do |o|
    [["Integer##{o}(Float)", %i[ib fr], "%a #{o} %b"], ["Float##{o}(Integer)", %i[fr ib], "%a #{o} %b"]]
  end + [["Integer comparisons(Float)", %i[ib fr], CMP], ["Float comparisons(Integer)", %i[fr ib], CMP],
         ["Float#divmod(Integer)", %i[fr ib], "%a.divmod(%b)"]]
  FLOAT1 = %w[to_i floor ceil round truncate].map { |m| ["Float##{m}", %i[f], "%a.#{m}", BOTH] } +
           [["Float#-@", %i[f], "-%a"]] +
           %w[abs nan? infinite? zero? to_s next_float prev_float to_r rationalize negative?].map { |m| ["Float##{m}", %i[f], "%a.#{m}"] } +
           %w[round floor].map { |m| ["Float##{m}/1", %i[f dg], "%a.#{m}(%b)"] } +
           [["Float#round(half: :even)", %i[f], "%a.round(half: :even)"], ["Float#round(half: :down)", %i[f], "%a.round(half: :down)"],
            ["Integer(Float)", %i[f], "Integer(%a)"]] +
           %w[sqrt cbrt log log2 log10 exp sin atan].map { |m| ["Math.#{m}", %i[f], "Math.#{m}(%a)"] } +
           [["Math.atan2", %i[fr fr], "Math.atan2(%a, %b)"], ["Math.hypot", %i[fr fr], "Math.hypot(%a, %b)"],
            ["Math.sqrt(Integer)", %i[i], "Math.sqrt(%a)"], ["Math.log(Integer)", %i[i], "Math.log(%a)"]]
  FORMAT = [["format %d", %i[i], 'format("%%d", %a)'], ["format %x", %i[i], 'format("%%x", %a)'],
            ["format %b", %i[i], 'format("%%b", %a)'], ["format %o", %i[i], 'format("%%o", %a)'],
            ["format %+.3e", %i[f], 'format("%%+.3e", %a)'], ["format %f", %i[f], 'format("%%f", %a)'],
            ["format %.17g", %i[f], 'format("%%.17g", %a)'], ["format %d(Float)", %i[fr], 'format("%%d", %a)'],
            ["interpolation(Integer)", %i[i], '"<#{%a}>"'], ["interpolation(Float)", %i[f], '"<#{%a}>"']]
  STRING = %w[size bytesize reverse upcase capitalize chars bytes ord succ inspect dump
              valid_encoding? each_char.to_a sum].map { |m| ["String##{m}", %i[s], "%a.#{m}"] } +
           %w[to_i to_f hex oct to_r].map { |m| ["String##{m}", %i[sn], "%a.#{m}"] } +
           [["String#to_i/1", %i[sn base], "%a.to_i(%b)"], ["Integer(String)", %i[sn], "Integer(%a)"],
            ["Float(String)", %i[sn], "Float(%a)"], ["String#[]", %i[s ix], "%a[%b]"],
            ["String#[]/2", %i[s2 ix2 len], "%a[%b, %c]"], ["String#[](Range)", %i[s rg], "%a[%b]"],
            ["String#byteslice", %i[s ix], "%a.byteslice(%b)"], ["String#byteslice/2", %i[s2 ix2 len], "%a.byteslice(%b, %c)"],
            ["String#getbyte", %i[s ix], "%a.getbyte(%b)"], ["String#*", %i[s rep], "%a * %b"],
            ["String#index", %i[s ix], '%a.index("", %b)'], ["String#rindex", %i[s ix], '%a.rindex("", %b)'],
            ["String#ljust", %i[s n], "%a.ljust(%b, \"*\")"], ["Integer#chr(Encoding)", %i[ix], "%a.chr(Encoding::UTF_8)"]]
  ARRAY = %w[size sum min max minmax sort first last uniq flatten tally inspect join].map { |m| ["Array##{m}", %i[a], "%a.#{m}"] } +
          [["Array#sum(0.0)", %i[a], "%a.sum(0.0)"], ["Array#inject(:+)", %i[a], "%a.inject(:+)"],
           ["Array#inject(:*)", %i[a], "%a.inject(:*)"], ["Array#include?(NaN)", %i[a], "%a.include?(Float::NAN)"],
           ["Array#index(-0.0)", %i[a], "%a.index(-0.0)"], ["Array#max(2)", %i[a], "%a.max(2)"],
           ["Array#each_cons", %i[a], "%a.each_cons(2).to_a"],
           ["Array#[]", %i[a2 ix], "%a[%b]"], ["Array#[]/2", %i[a2 ix2 len], "%a[%b, %c]"],
           ["Array#[](Range)", %i[a rg], "%a[%b]"], ["Array#fetch", %i[a2 ix], "%a.fetch(%b)"],
           ["Array#dig", %i[a2 ix], "%a.dig(%b)"], ["Array#values_at", %i[a2 ix], "%a.values_at(%b)"],
           ["Array#rotate", %i[a2 ix], "%a.rotate(%b)"], ["Array#first(n)", %i[a2 n], "%a.first(%b)"],
           ["Array#last(n)", %i[a2 n], "%a.last(%b)"], ["Array#take", %i[a2 n], "%a.take(%b)"],
           ["Array#drop", %i[a2 n], "%a.drop(%b)"], ["Array#flatten(n)", %i[a2 ix], "%a.flatten(%b)"],
           ["Array#*", %i[a rep], "%a * %b"], ["Array.new", %i[size], "Array.new(%a).size"],
           ["Array#combination", %i[a2 n], "%a.combination(%b).to_a"]]
  HASH = %w[size to_a keys invert first inspect].map { |m| ["Hash##{m}", %i[h], "%a.#{m}"] } +
         [["Hash#[] key? dig", %i[h hk], "[%a[%b], %a.key?(%b), %a.dig(%b)]"], ["Hash#fetch", %i[h hk], "%a.fetch(%b)"], ["Hash#first(n)", %i[h n], "%a.first(%b)"]]
  RANGE = %w[to_a size count first last min max minmax sum inspect].map do |m|
    ["Range##{m}", %i[r], "%a.#{m}", %w[sum size].include?(m) ? BOTH : nil]
  end + [["Range#first(n)", %i[r n], "%a.first(%b)"], ["Range#last(n)", %i[r n], "%a.last(%b)"],
         ["Range#include? cover? ===", %i[r rx], "[%a.include?(%b), %a.cover?(%b), %a === %b]"], ["Range#step", %i[r st], "%a.step(%b).first(3)"],
         ["Range#each", %i[r], "(n = 0; %a.each { |i| n += 1; break if n > 4 }; n)", BOTH],
         ["Range#reverse_each", %i[r], "%a.reverse_each.first(3)"], ["Range#each_slice", %i[r], "%a.each_slice(2).first(2)"]]
  # a walk is spelled into the template, never through the identity method
  LOOP = [["Integer#upto", %i[walk], "(x = []; %w0.upto(%w1) { |i| x << i }; x)", %w[lit]],
          ["Integer#downto", %i[walk], "(x = []; %w0.downto(%w1) { |i| x << i }; x)", %w[lit]],
          ["Integer#upto.to_a", %i[walk], "%w0.upto(%w1).to_a", %w[lit]],
          ["Integer#downto.size", %i[walk], "%w0.downto(%w1).size", %w[lit]],
          ["Range#each(edge)", %i[walk], "(x = []; (%w0..%w1).each { |i| x << i }; x)", %w[lit]],
          ["Range#sum(edge)", %i[walk], "(%w0..%w1).sum", %w[lit]],
          ["Integer#step", %i[ws st], "%w0.step(%w1, %b).first(4)", %w[lit]],
          ["Integer#step(block)", %i[ws st], "(x = []; %w0.step(%w1, %b) { |i| x << i; break if x.size > 3 }; x)", %w[lit]],
          ["Integer#times.size", %i[i], "%a.times.size"]]
  # The edge families: a long answer is asked for its size and ends.
  STRING_EDGE =
    ["size", "bytesize", "valid_encoding?", "encoding", "scrub", 'scrub("?")', "b.size", "frozen?", "upcase",
     "swapcase", "reverse.size", "chars.size", "ord", "chr", "sum", "inspect.size", "dump.size", "succ.size",
     'force_encoding("BINARY").size', 'b.force_encoding("UTF-8").valid_encoding?', 'unpack1("U*")',
     'encode("UTF-8", invalid: :replace, undef: :replace)', 'encode("US-ASCII")',
     'encode("US-ASCII", invalid: :replace, undef: :replace)', 'encode("UTF-8", "BINARY", invalid: :replace, undef: :replace, replace: "?")']
    .map { |m| ["String##{m}", %i[sx], "%a.#{m}"] } +
    [["String#<<", %i[sx], '(%a << "x").size'], ["String#+@ <<", %i[sx], '((+%a) << "é").bytesize'],
     ["String#dup.concat(binary)", %i[sx], '%a.dup.concat("\xFF".b).encoding'],
     ["String#force_encoding", %i[sx enc], "(x = %a.dup.force_encoding(%b); [x.size, x.valid_encoding?, x.encoding])"],
     ["String#encode", %i[sx enc], "%a.encode(%b)"]] +
    %w[center ljust rjust].map do |m|
      ["String##{m}", %i[s3 wd pad], "(r = %a.#{m}(%b, %c); [r.size, r.bytesize, r[0, 9], r.valid_encoding?])"]
    end +
    [["String#*(huge)", %i[sx rp3], "(%a * %b).size"], ["String#[](edge)", %i[sx ix3], "%a[%b]"],
     ["String#slice/2(edge)", %i[s3 ix3 ln3], "%a.slice(%b, %c)"], ["String#byteslice/2(edge)", %i[s3 ix3 ln3], "%a.byteslice(%b, %c)"],
     ["String#[](endless)", %i[s3 ix3], "%a[%b..]"], ["String#[](beginless)", %i[s3 ix3], "%a[..%b]"],
     ["String#insert", %i[s3 ix3], '%a.dup.insert(%b, "Z")'], ["String#slice!", %i[s3 ix3], "(x = %a.dup; [x.slice!(%b), x])"],
     ["String#[]=", %i[s3 ix3], '(x = %a.dup; x[%b] = "Q"; x)'], ["String#%", %i[fmt farg], "%a %% %b"],
     ["String#unpack", %i[ups ufm], "%a.unpack(%b)"],
     ["Array#pack", %i[pka pfm], "%a.pack(%b)"]] +
    [["String#succ(edge)", %i[ss], "%a.succ"], ["String#succ x3", %i[ss], "(x = %a; Array.new(3) { x = x.succ })"],
     ["String#upto", %i[ss], "%a.upto(%a.succ.succ).to_a"]]
  HASH_EDGE =
    ["size", "to_a.first(3)", "to_a.last(2)", "keys.last(2)", "first", "compare_by_identity?", "default",
     "default_proc.nil?", "sort_by { |k, v| v.to_s }.first(3)", "min_by { |k, v| v.to_s }", "max_by { |k, v| v.to_s }",
     "min_by(2) { |k, v| v.to_s }", "sort_by { |k, v| 0 }.first(3)", "min_by { |k, v| 0 }", "group_by { |k, v| v.class }.keys",
     "count { |k, v| v.nil? }", "find { |k, v| v == 1 }", "each_with_index.first(2)", "sum { |k, v| v.is_a?(Integer) ? v : 0 }",
     "dig(:a, :b, :c, 1, :d)", "to_a.size", "invert.size", "select { |k, v| v == 1 }.size"]
    .map { |m| ["Hash##{m}", %i[hx], "%a.#{m}"] } +
    [["Hash#[] (edge)", %i[hx hk2], "(x = %a; [x[%b], x.size])"], ["Hash#key? dig", %i[hx hk2], "[%a.key?(%b), %a.dig(%b)]"],
     ["Hash#fetch(edge)", %i[hx hk2], "%a.fetch(%b)"], ["Hash#fetch/2", %i[hx hk2], "%a.fetch(%b, :d)"],
     ["Hash#fetch{}", %i[hx hk2], "%a.fetch(%b) { |k| [k] }"], ["Hash#delete", %i[hx hk2], "(x = %a.dup; [x.delete(%b), x.size])"]]
  FLOAT_EDGE =
    %w[round floor ceil].map { |m| ["Float##{m}/1(edge)", %i[fe fd], "%a.#{m}(%b)"] } +
    [["Float#round(half: :even)/1", %i[fe fd], "%a.round(%b, half: :even)"]] +
    %w[to_i to_r to_s inspect floor ceil round rationalize next_float prev_float].map { |m| ["Float##{m}(edge)", %i[fe], "%a.#{m}"] } +
    [["Float#divmod(edge)", %i[fe fy], "%a.divmod(%b)"], ["Float#%(edge)", %i[fe fy], "%a %% %b"],
     ["Float#modulo(Integer)", %i[fe fyi], "%a.modulo(%b)"], ["Float#divmod(Integer)", %i[fe fyi], "%a.divmod(%b)"],
     ["Float#**(edge)", %i[fe pw], "%a ** %b"], ["Integer#**(Float)", %i[fyi fy], "%a ** %b"],
     ["Integer#to_f(2**53+1)", %i[i], "[%a.to_f, %a.to_f.to_i == %a]"], ["Float#<=>(Integer)", %i[fe fyi], "[%a <=> %b, %a == %b]"]]
  SYMBOL =
    %w[succ size to_s inspect upcase empty?].map { |m| ["Symbol##{m}", %i[sy], "%a.#{m}"] } +
    %w[to_proc.arity to_proc.lambda?].map { |m| ["Symbol##{m}", %i[sp], "%a.#{m}"] } +
    [["Symbol#to_proc.call", %i[sp], "%a.to_proc.call(5)"], ["Symbol#to_proc.call/2", %i[sp], "%a.to_proc.call(5, 2)"],
     ["Symbol#to_proc(String)", %i[sp], '%a.to_proc.call("ab")'], ["Array#map(&Symbol)", %i[sp], "[1, -2, 3].map(&%a)"],
     ["Symbol#<=>", %i[sy sy2], "[%a <=> %b, %a == %b, %a.casecmp(%b), %a.casecmp?(%b)]"],
     ["Symbol#<=>(other)", %i[sy2 farg], "[%a <=> %b, %a == %b]"], ["Symbol#[]", %i[sy2 ix3], "%a[%b]"]]
  STRUCT =
    %w[to_a to_h size members values inspect hash.class each.to_a].map { |m| ["Struct##{m}", %i[sv], "%a.#{m}"] } +
    [["Struct#==", %i[sv sv], "[%a == %b, %a.eql?(%b)]"], ["Struct#[]", %i[sv sx2], "%a[%b]"],
     ["Struct#dig", %i[sv sx2], "%a.dig(%b)"], ["Struct#values_at", %i[sv sx2], "%a.values_at(%b)"],
     ["Struct#[]=", %i[sv sx2], "(x = %a.dup; x[%b] = 9; x.to_a)"], ["Struct.new(edge)", %i[snew], "%a.to_a", %w[lit]],
     ["Struct.keyword_init?", %i[sv], "%a.class.keyword_init?"]]
  FAMILIES = { "integer" => INT2 + INT1, "float" => FLOAT2 + MIXED + FLOAT1, "format" => FORMAT, "string" => STRING,
               "array" => ARRAY, "hash" => HASH, "range" => RANGE, "loop" => LOOP, "string-edge" => STRING_EDGE,
               "hash-edge" => HASH_EDGE, "float-edge" => FLOAT_EDGE, "symbol" => SYMBOL, "struct" => STRUCT }.freeze
  OPS = FAMILIES.values.flatten(1).freeze

  Case = Struct.new(:id, :op, :form, :kinds, :expr, :slot)

  module_function

  # The operands of an op, every combination of its sets' values, then the
  # random near-edge pairs of a binary Integer op.
  def tuples(op, rng)
    _, sets, = op
    all = sets.map { |s| SETS.fetch(s) }.inject([[]]) { |acc, vs| acc.product(vs).map { |t, v| t + [v] } }
    return all unless [%i[ib ir], %i[ib sh], %i[ib ex]].include?(sets)
    edges = [2**30, 2**31, 2**32, 2**53, 2**62, 2**63, 2**64]
    near = -> { (edges.sample(random: rng) + rng.rand(-3..3)) * (rng.rand(2).zero? ? 1 : -1) }
    small = sets[1] == :ir ? near : -> { rng.rand(-2..66) }
    all + Array.new(RANDOM) { ints(near.call, small.call) }
  end

  # The expression of an op on `vals` in `form`: lit spells the operands,
  # opaque hands each through an identity method.
  def expr(template, vals, form)
    names = %w[a b c]
    spell = ->(i) { form == "lit" ? "(#{vals[i][0]})" : "__#{names[i]}(#{vals[i][0]})" }
    out = template.gsub(/%w([01])/) { vals[0][0].split(", ")[$1.to_i] }
    out = out.gsub("%%", "\u0001")
    out = out.gsub(/%([abc])/) { spell.call(names.index($1)) }
    out.tr("\u0001", "%")
  end

  def cases(ops, seed)
    rng = Random.new(seed)
    out = []
    ops.each do |op|
      tuples(op, rng).each do |vals|
        (op[3] || %w[opaque]).each do |form|
          out << Case.new(out.size + 1, op[0], form, vals.map(&:last).join(","), expr(op[2], vals, form))
        end
      end
    end
    out.uniq(&:expr).each_with_index { |c, i| c.id = i + 1 }
  end

  # The program of `cases`, and the line each case is on. The cases of one
  # slot (one op, form and operand kinds) share their identity methods,
  # `__a<slot>`, so the slots of a program do not widen each other's types.
  def program(cases)
    # the first argument is the index of the case to start from
    head = ["STDOUT.sync = true", "__from = ARGV.empty? ? 0 : ARGV[0].to_i", *prelude(cases.map(&:expr))]
    cases.map(&:slot).uniq.each { |s| head.concat(%w[a b c].map { |n| "def __#{n}#{s}(x) = x" }) }
    lines = {}
    body = cases.map.with_index do |c, i|
      lines[head.size + i + 1] = c
      e = c.expr.gsub(/\b__([abc])\(/) { "__#{$1}#{c.slot}(" }
      # a method each: one C function of every case is slow to compile
      "def __t#{i}; print \"#{c.id}: \"; p(#{e}); " \
        "rescue Exception => e; puts \"E \#{e.class} | \#{e.message.inspect}\"; end"
    end
    calls = cases.each_index.map { |i| "__t#{i} if __from <= #{i}" }
    [(head + body + calls).join("\n") + "\n", lines]
  end

  # One run: its stdout, the lines it answered by case id, and how it ended.
  Run = Struct.new(:out, :err, :answers, :state)

  # Jobs on `jobs` threads; a job may add more. run answers when every job,
  # added before or during it, is done.
  class Pool
    def initialize(jobs, what)
      @jobs = jobs
      @what = what
      @queue = []
      @lock = Mutex.new
      @cond = ConditionVariable.new
      @active = 0
      @done = 0
    end

    def add(&job)
      @lock.synchronize do
        @queue << job
        @cond.signal
      end
    end

    def run
      Array.new(@jobs) do
        Thread.new do
          loop do
            job = @lock.synchronize do
              @cond.wait(@lock) while @queue.empty? && @active.positive?
              break nil if @queue.empty?
              @active += 1
              @queue.shift
            end
            break unless job
            begin
              job.call
            ensure
              @lock.synchronize do
                @active -= 1
                @done += 1
                $stderr.print "\r#{@done} #{@what}, #{@queue.size} queued"
                @cond.broadcast
              end
            end
          end
        end
      end.each(&:join)
      $stderr.puts
    end
  end

  class Probe
    attr_reader :results, :wanted, :left_out, :lock
    attr_accessor :pool

    def initialize(spinel, ruby, work, timeout, keep)
      @spinel = spinel
      @ruby = ruby
      @work = work
      @timeout = timeout
      @keep = keep
      @lock = Mutex.new
      @seq = 0
      @wanted = {}            # case id => ruby's line
      @left_out = []          # cases ruby does not answer
      @results = Hash.new { |h, k| h[k] = {} } # mode => {case id => [kind, got, note]}
    end

    def scratch
      @lock.synchronize { @seq += 1 }.then { |n| File.join(@work, n.to_s).tap { |d| FileUtils.mkdir_p(d) } }
    end

    # Runs argv to its end or for `timeout` seconds; [stdout, stderr, state]
    # with state nil for an exit 0, else "exit N", "signal N" or "timeout".
    def spawn(argv, dir, tag, timeout, limit)
      out = File.join(dir, "#{tag}.out")
      err = File.join(dir, "#{tag}.err")
      opts = { in: File::NULL, out: out, err: err, pgroup: true }
      opts[:rlimit_as] = MEMORY if limit
      pid = Process.spawn(*argv, **opts)
      deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + timeout
      status = nil
      loop do
        _, status = Process.waitpid2(pid, Process::WNOHANG)
        break if status
        if Process.clock_gettime(Process::CLOCK_MONOTONIC) > deadline
          Process.kill("KILL", -pid) rescue nil
          Process.waitpid2(pid)
          break
        end
        sleep 0.01
      end
      state = if status.nil? then "timeout"
              elsif status.signaled? then "signal #{status.termsig}"
              elsif !status.success? then "exit #{status.exitstatus}"
              end
      [File.binread(out), File.binread(err).force_encoding(Encoding::UTF_8).scrub, state]
    end

    # A line is read as UTF-8, its invalid bytes spelled \xHH, so that it
    # joins the report's text.
    def answers(out)
      out.each_line.filter_map do |l|
        next unless l =~ /\A(\d+): (.*)\n\z/m
        a = $2.force_encoding(Encoding::UTF_8)
        [$1.to_i, a.valid_encoding? ? a : a.scrub { |b| b.bytes.map { |x| format("\\x%02X", x) }.join }]
      end.to_h
    end

    # Runs a program of `cases` from its first case on: a run that stops part
    # way stopped in its first unanswered case (stdout is synced), and the
    # program is run again from the case after it. Answers the answers by
    # case id and the cases it stopped in, [case, how, its last stderr line].
    def run_through(argv, cases, dir, tag)
      got = {}
      stops = []
      from = 0
      while from < cases.size
        out, err, state = spawn(argv + [from.to_s], dir, tag, @timeout, true)
        got.merge!(answers(out))
        i = (from...cases.size).find { |j| !got.key?(cases[j].id) }
        break unless i
        stops << [cases[i], state || "stops", (err.lines.last || "").strip[0, 200]]
        from = i + 1
      end
      [got, stops]
    end

    def run_ruby(cases)
      dir = scratch
      src = File.join(dir, "probe.rb")
      File.binwrite(src, BoundaryProbe.program(cases)[0])
      run_through([@ruby, "--enable-frozen-string-literal", src], cases, dir, "ruby")
    ensure
      FileUtils.rm_rf(dir) unless @keep
    end

    # Ruby's answers. A case its run stops in is left out, and so is one it
    # answers NoMemoryError, which says how much memory the run had (MEMORY).
    def want(cases)
      got, stops = run_ruby(cases)
      @lock.synchronize do
        cases.each do |c|
          next unless got.key?(c.id)
          next @left_out << c if got[c.id].start_with?("E NoMemoryError")
          @wanted[c.id] = got[c.id]
        end
        @left_out.concat(stops.map(&:first))
      end
    end

    # Builds and runs `cases` with spinel; [:built, answers, stops] (as
    # run_through) or [:refused or :nobuild, diagnostics, the cases they name].
    def run_spinel(cases, mode)
      dir = scratch
      src = File.join(dir, "probe.rb")
      text, lines = BoundaryProbe.program(cases)
      File.binwrite(src, text)
      bin = File.join(dir, "probe.bin")
      out, err, state = spawn([@spinel, src, "-o", bin, *MODES[mode]], dir, "build", 300, false)
      if state || !File.exist?(bin)
        said = err + out.dup.force_encoding(Encoding::UTF_8).scrub
        named = said.scan(/probe\.rb:(\d+)/).map { |(n)| lines[n.to_i] }.compact.uniq
        kind = said.match?(/^spinel: \d+ refusals?, nothing written/) ? :refused : :nobuild
        diag = said.lines.reject { |l| l.include?("nothing written") }
        return [kind, diag, named]
      end
      [:built, *run_through([bin], cases, dir, "run")]
    ensure
      FileUtils.rm_rf(dir) unless @keep
    end

    # The kind of difference between ruby's line and spinel's, nil for none.
    def judge(want, got, mode)
      wclass = want.start_with?("E ") && want.split(" | ").first
      gclass = got.start_with?("E ") && got.split(" | ").first
      return nil if want == got || (wclass && wclass == gclass)
      if gclass
        return "range" if mode == "default" && gclass == "E RangeError" && got.match?(OVERFLOW)
        "wrong-exception"
      else
        "wrong-answer"
      end
    end

    def record(mode, c, kind, got, note = nil)
      @lock.synchronize { @results[mode][c.id] = [kind, got, note] }
    end

    # The diagnostic that names `c`'s line, else the first error, else the
    # first line.
    def diag_for(diag, c, lines_of)
      line = lines_of.key(c)
      mine = line ? diag.select { |l| l.include?("probe.rb:#{line}:") } : []
      hit = mine.find { |l| l.match?(/error|not supported|unsupported|cannot/) } || mine.first ||
            diag.find { |l| l.match?(/\berror\b/) } || diag.find { |l| !l.strip.empty? } || ""
      hit.strip.sub(%r{\A.*?probe\.rb:\d+:(\d+:)? ?}, "")[0, 200]
    end

    # Asks spinel `cases` in `mode`, splitting what fails as a whole.
    def ask(cases, mode)
      return if cases.empty?
      kind, a, named = run_spinel(cases, mode)
      if kind == :built
        cases.each do |c|
          next unless (got = a[c.id])
          k = judge(@wanted[c.id], got, mode)
          record(mode, c, k, got) if k
        end
        named.each { |c, how, said| record(mode, c, "crash", how, said) }
      else
        k = kind == :refused ? "refused" : "build-failure"
        lines_of = BoundaryProbe.program(cases)[1]
        if cases.size == 1
          record(mode, cases[0], k, "", diag_for(a, cases[0], lines_of))
        elsif !named.empty? && kind == :refused
          named.each { |c| record(mode, c, k, "", diag_for(a, c, lines_of)) }
          later(cases - named, mode)
        elsif !named.empty? && named.size < cases.size
          named.each { |c| later([c], mode) }
          later(cases - named, mode)
        else
          half = cases.size / 2
          later(cases[0, half], mode)
          later(cases[half..], mode)
        end
      end
    end

    def later(cases, mode)
      @pool.add { ask(cases, mode) } unless cases.empty?
    end

    # A case alone: [kind, got, note] as ask would record it.
    def alone(c, mode)
      kind, a, = run_spinel([c], mode)
      return [kind == :refused ? "refused" : "build-failure", "", a.join[0, 200]] unless kind == :built
      got = a[c.id]
      return ["crash", "stops", nil] unless got
      [judge(@wanted[c.id], got, mode), got, nil]
    end
  end

  # Runs the block over `items` on `jobs` threads, with a progress line.
  # The jobs the block adds to the probe's pool may add more.
  def parallel(probe, items, jobs, what, &block)
    probe.pool = Pool.new(jobs, what)
    items.each { |i| probe.pool.add { block.call(i) } }
    probe.pool.run
  end

  # The programs: the cases of one op, form and operand kinds are a slot,
  # and slots are packed into programs of BATCH cases.
  def batches(all)
    slots = all.group_by { |c| [c.op, c.form, c.form == "lit" ? "" : c.kinds] }.values
    slots.each_with_index { |cs, i| cs.each { |c| c.slot = i } }
    out = [[]]
    slots.flatten.each do |c|
      out << [] if out.last.size >= BATCH
      out.last << c
    end
    out.reject(&:empty?)
  end

  def slug(s) = s.gsub(/[^A-Za-z0-9.?!_-]+/) { |m| m.bytes.map { |b| format("%02x", b) }.join }.then { |x| x[0, 80] }

  USAGE = "usage: ruby tools/#{NAME}.rb [-j N] [--mode default|promote|both] [--ops RE] [--family F,..] [--seed S] " \
          "[--out DIR] [--timeout SEC] [--keep]".freeze

  def main(argv)
    root = File.expand_path("..", __dir__)
    jobs = 4
    modes = MODES.keys
    pattern = nil
    families = FAMILIES.keys
    seed = 1
    timeout = 5
    keep = false
    out = File.join(root, "build", "boundary-probe")
    args = argv.dup
    begin
      until args.empty?
        case (arg = args.shift)
        when "-j", "--jobs" then jobs = Integer(args.shift)
        when /\A-j(\d+)\z/ then jobs = $1.to_i
        when "--mode" then modes = { "both" => MODES.keys, "default" => ["default"], "promote" => ["promote"] }.fetch(args.shift) { raise ArgumentError }
        when "--ops" then pattern = Regexp.new(args.shift || raise(ArgumentError))
        when "--family" then families = (args.shift || raise(ArgumentError)).split(",").each { |f| FAMILIES.key?(f) || raise(ArgumentError, "no family #{f} (#{FAMILIES.keys.join(", ")})") }
        when "--seed" then seed = Integer(args.shift)
        when "--timeout" then timeout = Integer(args.shift)
        when "--out" then out = File.expand_path(args.shift || raise(ArgumentError))
        when "--keep" then keep = true
        else raise ArgumentError
        end
      end
      raise ArgumentError unless jobs.positive? && timeout.positive?
    rescue ArgumentError, TypeError, RegexpError => e
      warn "#{NAME}: #{e.message}" unless e.message == "ArgumentError"
      warn USAGE
      return 4
    end
    spinel = File.expand_path(ENV["SPINEL"] || File.join(root, "spinel"))
    unless File.executable?(spinel)
      warn "#{NAME}: no spinel at #{spinel} (build it, or set SPINEL)"
      return 4
    end
    ruby = ENV["RUBY"] || RbConfig.ruby
    ops = families.flat_map { |f| FAMILIES[f] }.select { |op| pattern.nil? || op[0].match?(pattern) }
    if ops.empty?
      warn "#{NAME}: no operation matches #{pattern.inspect}"
      return 4
    end
    if File.directory?(out) && !Dir.empty?(out) && !File.exist?(File.join(out, "summary.txt"))
      warn "#{NAME}: #{out} holds files the tool did not write; give --out an empty or new directory"
      return 4
    end
    FileUtils.rm_rf(out)
    FileUtils.mkdir_p(out)
    File.write(File.join(out, "summary.txt"), "run in progress\n")
    work = keep ? File.join(out, "work") : Dir.mktmpdir("boundary-probe")
    started = Process.clock_gettime(Process::CLOCK_MONOTONIC)
    begin
      all = cases(ops, seed)
      batches = batches(all)
      probe = Probe.new(spinel, ruby, work, timeout, keep)
      parallel(probe, batches, jobs, "programs under ruby") { |b| probe.want(b) }
      asked = all - probe.left_out
      tasks = modes.flat_map { |m| batches.map { |b| [m, b - probe.left_out] } }.reject { |_, b| b.empty? }
      parallel(probe, tasks, jobs, "programs under spinel") { |m, b| probe.ask(b, m) }
      by_id = all.to_h { |c| [c.id, c] }
      # the groups, and their minimal programs
      groups = []
      modes.each do |m|
        probe.results[m].group_by { |id, (k, _)| [k, by_id[id].op] }.each do |(k, op), rs|
          cs = rs.map { |id, _| by_id[id] }.sort_by { |c| [c.form == "lit" ? 0 : 1, c.expr.size, c.id] }
          groups << [m, k, op, cs]
        end
      end
      groups.sort_by! { |m, k, op, cs| [modes.index(m), KINDS.index(k), -cs.size, op] }
      minimal = {}
      confirm = groups.reject { |_, k, _, _| %w[refused range].include?(k) }
      parallel(probe, confirm, jobs, "groups asked alone") do |m, k, op, cs|
        found = cs.first(CONFIRM).find { |c| probe.alone(c, m)[0] == k }
        probe.lock.synchronize { minimal[[m, k, op]] = found }
      end
      took = Process.clock_gettime(Process::CLOCK_MONOTONIC) - started
      # the files
      groups.each do |m, k, op, cs|
        dir = File.join(out, m, k)
        FileUtils.mkdir_p(dir)
        rep = minimal[[m, k, op]] || cs.first
        res = probe.results[m]
        File.write(File.join(dir, "#{slug(op)}.txt"),
                   cs.map { |c| "#{c.expr}\n  ruby:   #{probe.wanted[c.id]}\n  spinel: #{res[c.id][1]}#{res[c.id][2] ? "  (#{res[c.id][2]})" : ""}\n" }.join)
        File.write(File.join(dir, "#{slug(op)}.rb"),
                   "# #{NAME} #{m} #{k} #{op}: #{cs.size} cases#{minimal[[m, k, op]] ? ", this one alone too" : (confirm.any? { |g| g[0, 3] == [m, k, op] } ? ", none of the first #{CONFIRM} alone" : "")}\n" \
                   "# ruby:   #{probe.wanted[rep.id]}\n# spinel: #{res[rep.id][1]}#{res[rep.id][2] ? "  (#{res[rep.id][2]})" : ""}\n" +
                   "#{prelude([rep.expr]).map { |l| "#{l}\n" }.join}def __a(x) = x\ndef __b(x) = x\ndef __c(x) = x\np(#{rep.expr})\n")
      end
      version = IO.popen([spinel, "--version"], err: File::NULL, &:read).strip
      rv = IO.popen([ruby, "-e", "print RUBY_DESCRIPTION"], &:read)
      s = ["spinel: #{version}", "ruby: #{rv}", "",
           "operations: #{ops.size}, cases: #{all.size} (#{all.count { |c| c.form == "lit" }} literal, " \
           "#{all.count { |c| c.form == "opaque" }} through a method), programs: #{batches.size}",
           "left out (ruby does not answer): #{probe.left_out.size}", ""]
      modes.each do |m|
        res = probe.results[m]
        counts = KINDS.map { |k| [k, res.count { |_, (kk, _)| kk == k }] }
        s << "#{m}: #{asked.size - res.size} as ruby, " + counts.map { |k, n| "#{n} #{k}" }.join(", ")
      end
      s << "" << "groups (mode, kind, operation, cases, the minimal program's expression, ruby's answer, spinel's):"
      groups.each do |m, k, op, cs|
        rep = minimal[[m, k, op]] || cs.first
        got = probe.results[m][rep.id]
        mark = minimal[[m, k, op]] ? "" : (%w[refused range].include?(k) ? "" : " [not alone]")
        s << format("  %-7s %-15s %-26s %5d  p(%s)%s", m, k, op, cs.size, rep.expr[0, 90], mark)
        s << "  #{" " * 57}ruby #{probe.wanted[rep.id].to_s[0, 70]}  spinel #{(got[1].to_s.empty? ? got[2] : got[1]).to_s[0, 90]}"
      end
      s << "" << format("wall time: %ds (jobs %d)", took, jobs)
      report = s.join("\n") + "\n"
      File.write(File.join(out, "summary.txt"), report)
      puts report
      wrong = modes.any? { |m| probe.results[m].any? { |_, (k, _)| WRONG.include?(k) } }
      wrong ? 1 : 0
    rescue StandardError => e
      warn "#{NAME}: #{e.class}: #{e.message}\n#{e.backtrace.first(3).join("\n")}"
      4
    ensure
      FileUtils.rm_rf(work) unless keep
    end
  end
end

exit BoundaryProbe.main(ARGV) if $PROGRAM_NAME == __FILE__
