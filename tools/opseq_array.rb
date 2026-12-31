# Array operations share a table. Each element type supplies its values,
# block expressions, predicates, sort keys and validity check.

module OpSeqGen
  # An index the array `g.a` has, the one past its end, one before its
  # start, or one read off its size when the step runs.
  ARRAY_INDEX = lambda do |g|
    n = g.a.size
    case g.int(14)
    when 0..4 then n.zero? ? "0" : g.int(n).to_s
    when 5, 6 then n.zero? ? "-1" : (-1 - g.int(n)).to_s
    when 7 then n.to_s
    when 8 then "A.size - 1"
    when 9 then "A.size / 2"
    when 10 then "A.size"
    when 11, 12 then (n + 1 + g.int(3)).to_s
    else (-n - 1 - g.int(2)).to_s
    end
  end

  ARRAY_RANGE = lambda do |g|
    i = ARRAY_INDEX.call(g)
    j = ARRAY_INDEX.call(g)
    case g.int(6)
    when 0, 1 then "#{i}..#{j}"
    when 2 then "#{i}...#{j}"
    when 3 then "#{i}.."
    when 4 then "..#{j}"
    else "0..#{j}"
    end
  end

  # A literal of `n` values of the draw `v`.
  def self.array_lit(g, v, n) = "[#{Array.new(n) { v.call(g) }.join(', ')}]"

  ARRAY_OPS = [
    # longer
    ["A.push(V)", w: 6], "A.push(V, V)", ["A << V", w: 4], "A.append(V)", ["A.unshift(V)", w: 3],
    "A.unshift(V, V)", "A.prepend(V)", ["A.insert(I, V)", w: 3], "A.insert(I, V, V)", "A.concat(B)",
    "A.concat(L)", "A.concat(L, L)", "A.push(*B)", "A.unshift(*L)", "A += L", "A = A + B", "A.concat(A)",
    "A.push(*A)", "A.insert(I, *L)", "A.unshift(*A)", "A *= 2",
    # shorter
    ["A.pop", w: 4], "A.pop(N)", ["A.shift", w: 5], "A.shift(N)", ["A.delete_at(I)", w: 3], "A.delete(V)",
    "A.delete(V) { :none }", "A.slice!(I)", "A.slice!(I, N)", "A.slice!(R)", "A.clear", "A -= L",
    "A.select! { |x| P }", "A.filter! { |x| P }", "A.reject! { |x| P }", "A.delete_if { |x| P }",
    "A.keep_if { |x| P }", "A.uniq!", "A.uniq! { |x| C }", "A.compact!", "A = A.take(N)", "A = A.drop(N)",
    "A = A.first(N)", "A = A.last(N)", "A.pop while A.size > N", "A.shift until A.size <= N",
    "A &= B", "A |= L",
    # in place
    ["A[I] = V", w: 5], "A[I, N] = L", "A[I, N] = V", "A[R] = L", "A.fill(V)", "A.fill(V, I)",
    "A.fill(V, I, N)", "A.fill(V, R)", "A.rotate!", "A.rotate!(N)", "A.rotate!(-N)", "A.reverse!", "A.sort!",
    "A.sort! { |x, y| y <=> x }", "A.sort_by! { |x| [C, x] }", "A.map! { |x| F }", "A.collect! { |x| F }",
    "A.replace(B)", "A.replace(L)", "A.replace(A)", "A, B = B, A", "A.each_with_index { |x, i| A[i] = x }",
    "A.size.times { |i| A[i] = A[A.size - 1 - i] }", "i = 0; while i < A.size; x = A[i]; A[i] = F; i += 1; end",
    "A.each_index { |i| x = A[i]; A[i] = F }", "A.push(A.shift) unless A.empty?",
    "A.unshift(A.pop) unless A.empty?", "A[0], A[-1] = A[-1], A[0] unless A.empty?", "A.flatten!",
    # the second array
    "B = A.dup", "B = A.clone", "B = A + L", "B = A[I, N] || B", "B = A.first(N)", "B = A.take(N)",
    "B = A.drop(N)", "B = A.reverse", "B = A.select { |x| P }", "B = A.map { |x| F }", "B = A; B.push(V); B = A.dup", "B.push(V)",
    "B << V", "B.shift", "B.pop", "B.clear", "B.unshift(V)", "B.concat(A)", "B.replace(A)",
    "A.each { |x| B << x }", "A.each_with_index { |x, i| B[i] = x }", "A.reverse_each { |x| B.unshift(x) }",
    # read
    "A.size", "A.length", "A.empty?", "A.any?", "A.none?", "A.first", "A.first(N)", "A.last", "A.last(N)",
    ["A[I]", w: 3], "A[I, N]", "A[R]", "A.at(I)", "A.dig(I)", "A.fetch(I, V)", ["A.fetch(I)", raises: true],
    "A.fetch(I) { |i| i }", "A.values_at(I, I)", "A.values_at(R)", "A.take(N)", "A.drop(N)",
    "A.take_while { |x| P }", "A.drop_while { |x| P }", "A.slice(I, N)", "A.slice(R)", "A.index(V)",
    "A.find_index(V)", "A.rindex(V)", "A.index { |x| P }", "A.rindex { |x| P }", "A.include?(V)",
    "A.member?(V)", "A.count", "A.count(V)", "A.count { |x| P }", "A.reverse", "A.rotate", "A.rotate(N)",
    "A.rotate(-N)", "A.uniq", "A.uniq { |x| C }", "A.compact", "A.flatten", "A.flatten(1)", "A.join",
    'A.join(",")', "A.inspect", "A.to_s", "A.to_a", "A.dup", "A.dup == A", "A + B", "A - B", "A & B",
    "A | B", "A * N", 'A * "-"', "A == B", "A != B", "A.eql?(B)", "A <=> B", "A.hash == A.dup.hash",
    "A.equal?(A)", "A.equal?(B)", "A.frozen?", "A.zip(B)", "A.zip(B, A)", "A.first(3).product(L)",
    "A.each_slice(M).to_a", "A.each_cons(M).to_a", "A.each_with_index.to_a",
    "A.each_with_index.map { |x, i| [i, x] }", "A.each_with_object([]) { |x, acc| acc << x }",
    "A.map { |x| F }", "A.collect { |x| F }", "A.flat_map { |x| [x, x] }", "A.select { |x| P }",
    "A.filter { |x| P }", "A.reject { |x| P }", "A.partition { |x| P }", "A.group_by { |x| C }",
    "A.chunk_while { |x, y| x == y }.to_a", "A.slice_when { |x, y| x != y }.to_a", "A.tally",
    "A.find { |x| P }", "A.detect { |x| P }", "A.find_all { |x| P }", "A.any? { |x| P }", "A.all? { |x| P }",
    "A.none? { |x| P }", "A.one? { |x| P }", "A.min_by { |x| C }", "A.max_by { |x| C }",
    "A.sort_by { |x| [C, x] }", "A.minmax_by { |x| C }", "A.sort", "A.sort { |x, y| y <=> x }", "A.min", "A.max",
    "A.minmax", "A.min(N)", "A.max(N)", "A.sum", "A.sum { |x| C }", "A.inject(:+)",
    "A.inject { |s, x| s + x }", "A.reduce(V) { |s, x| s + x }", "A.filter_map { |x| F if P }",
    "A.reverse_each.to_a", "A.cycle.first(N)", "A.lazy.map { |x| F }.first(N)",
    "A.first(5).combination(2).to_a", "A.first(4).permutation(2).to_a", "A.each_slice(M).map { |s| s.size }",
    "A.transpose", "A.assoc(V)", "A.rassoc(V)", "A.map(&:to_s)", "A.map(&:inspect)", "A.to_h { |x| [x, 1] }",
    "A.zip(A).to_h", "A.sort.bsearch { |x| x >= V }", "A.find_index { |x| P }", "A.each_index.to_a",
    "A.each_with_index.select { |x, i| i.even? }.map(&:first)", "A.first(N).sum", "A.last(N).reverse",
    "A.sum(0.0)", "A.take(3).cycle(2).to_a", "A.each_entry.to_a", "A.values_at(0, -1, I)",
    "A.dup.push(V).size", "A.clone.clear.size", "A.to_a.equal?(A)", "A.first.inspect", "A.last.to_s",
    "A.compact.size", "A.minmax.inspect", "A.count(nil)", "A.include?(nil)", "A.index(nil)",
  ].freeze

  INT_VALUE = lambda do |g|
    case g.int(20)
    when 0..13 then g.int(-3..12).to_s
    when 14..16 then g.int(100..1000).to_s
    when 17 then g.pick(%w[2147483647 2147483648 -2147483648 4294967296]).to_s
    when 18 then g.pick(%w[1099511627776 -1099511627776 1073741823 1073741824]).to_s
    else "0"
    end
  end
  FLOAT_VALUE = ->(g) { g.pick(%w[0.0 0.5 1.5 -2.25 3.0 100.0 -0.5 1.0e10 0.0025 7.75 -1.0 2.0]) }
  STR_VALUE = lambda do |g|
    g.pick(['"a"', '"b"', '"bc"', '""', '"zz"', '"hello"', '"é"', '"日本"', '"a b"', '"B"', '"10"', '"9"',
            '"abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz"'])
  end
  SYM_VALUE = ->(g) { g.pick([":a", ":b", ":c", ":foo", ":bar", ":z", ":ab", ':"x y"']) }
  NESTED_VALUE = ->(g) { g.pick(["[]", "[1]", "[1, 2]", "[3, 4, 5]", "[2, 1]", "[0]", "[1, 2, 3, 4, 5, 6, 7, 8, 9]"]) }
  MIXED_VALUE = lambda do |g|
    case g.int(8)
    when 0, 1 then INT_VALUE.call(g)
    when 2 then FLOAT_VALUE.call(g)
    when 3 then STR_VALUE.call(g)
    when 4 then SYM_VALUE.call(g)
    when 5 then g.pick(%w[nil true false])
    when 6 then g.pick(["[1, 2]", "[]", '["a", nil]', "{a: 1}", "{}", "(1..3)"])
    else "nil"
    end
  end
  NILGAP_VALUE = ->(g) { g.chance(0.2) ? "nil" : INT_VALUE.call(g) }

  # name => [value, F bodies, P bodies, C bodies, what an element may be]
  ARRAY_ELEMENTS = {
    "int" => [INT_VALUE, ["x + 1", "x - 1", "-x", "x % 7", "x / 2", "x.abs", "x ^ 1", "x & 255", "(x * 3) % 1000", "x"],
              ["x > V", "x.even?", "x.odd?", "x == V", "x < V", "x.zero?", "x != V", "x >= 0", "true", "false"],
              ["-x", "x % 3", "x.abs", "x", "x.to_s", "x & 1"], ->(x) { x.is_a?(Integer) && x.abs < 2**44 }],
    "float" => [FLOAT_VALUE, ["x + 0.5", "x * 0.5", "-x", "x / 2.0", "x.abs", "x.floor.to_f", "x.round(1)", "x"],
                ["x > V", "x.zero?", "x < V", "x == V", "x.finite?", "x >= 0.0", "x != V"],
                ["-x", "x.abs", "x", "x.to_i", "x.to_s"], ->(x) { x.is_a?(Float) && x.finite? && x.abs < 1e15 }],
    "str" => [STR_VALUE, ['x + "z"', "x.upcase", "x * 2", "x.reverse", "x[0, 1]", "x.succ", "x.dup", "x.capitalize", "x"],
              ["x.size > 1", "x == V", "x < V", "x.empty?", 'x.start_with?("a")', "x != V", 'x.include?("b")'],
              ["x.size", "x", "x.reverse", "x.bytesize", "x.downcase"], ->(x) { x.is_a?(String) && x.bytesize <= 200 }],
    "sym" => [SYM_VALUE, ["x.succ", "x.upcase", "x.to_s.reverse.to_sym", "(x.to_s + \"q\").to_sym", "x"],
              ["x == V", "x > V", "x.size > 1", "x != V", "x.to_s.include?(\"a\")"],
              ["x", "x.size", "x.to_s", "x.to_s.reverse"], ->(x) { x.is_a?(Symbol) && x.size <= 40 }],
    "nested" => [NESTED_VALUE, ["x + [0]", "x.reverse", "x.take(1)", "x.dup", "[x.size]", "x.sort", "x.rotate", "x"],
                 ["x.empty?", "x.size > 1", "x == V", "x.include?(1)", "x.first == 1", "x != V"],
                 ["x.size", "x.sum", "x.first.to_i", "x", "x.inspect"],
                 ->(x) { x.is_a?(Array) && x.size <= 40 && x.all?(Integer) }],
    "mixed" => [MIXED_VALUE, ["x", "x.to_s", "[x]", "x.nil? ? 0 : x", "x.inspect", "x.class.name", "x.dup"],
                ["x.nil?", "x == V", "x.is_a?(Integer)", "x.is_a?(String)", "x", "!x", "x.respond_to?(:size)", "x != V"],
                ["x.to_s", "x.inspect.size", "x.class.name", "x.to_s.size", "x.hash == x.hash"], ->(_) { true }],
    "nilgap" => [NILGAP_VALUE, ["x && x + 1", "x.nil? ? 0 : x", "x", "x.to_i", "x && -x", "x ? nil : 1"],
                 ["x.nil?", "x", "x == V", "!x.nil? && x > 2", "x.to_i > 1", "x != V"],
                 ["x.to_i", "x.nil? ? 0 : -x", "x.to_s", "x.inspect"],
                 ->(x) { x.nil? || (x.is_a?(Integer) && x.abs < 2**44) }],
  }.freeze

  # More of the same for one kind of element.
  ARRAY_EXTRA = {
    "int" => ["A.fill { |i| i * 2 }", "A.fill(I) { |i| i + 1 }", "A.pack(\"C*\").bytes", "A.pack(\"N*\").unpack(\"N*\")",
              "A.sum.to_f", "A.map(&:succ)", "A.sum { |x| x * 2 }", "A.max - A.min unless A.empty?",
              "A.each_with_index { |x, i| A[i] = x + i }", "i = A.size - 1; while i >= 0; A[i] += 1; i -= 1; end",
              "A.map!.with_index { |x, i| x + i }", "A.inject(0) { |s, x| s ^ x }", "A.sort.reverse",
              "A.each_slice(M).map(&:sum)", "A.each_cons(M).map { |c| c.sum }", "A.reduce(:+)",
              "A[I] += 1 if A.size > 0", "A.select(&:even?)", "A.reject(&:odd?)", "A.partition(&:zero?)",
              "A.map { |x| x.to_f }", "A.map { |x| x.to_s }"],
    "float" => ["A.fill { |i| i * 0.5 }", "A.sum.round(3)", "A.map(&:to_i)", "A.map(&:floor)", "A.map(&:abs)",
                "A.sum { |x| x * 2.0 }", "A.max - A.min unless A.empty?", "A.inject(0.0) { |s, x| s + x }",
                "A.each_with_index { |x, i| A[i] = x + i }", "A.map { |x| x.round }", "A.sort.reverse",
                "A.pack(\"E*\").unpack(\"E*\")", "A.minmax.sum", "A.map(&:to_s)"],
    "str" => ["A.join.size", "A.map(&:size)", "A.map(&:upcase)", "A.map(&:to_sym)", "A.sort_by { |x| [x.size, x] }",
              "A.each { |x| x << \"!\" unless x.frozen? }", "A.map!(&:dup)", "A.map(&:frozen?)", "A.join(\"é\")",
              "A.sum(\"\")", "A.inject(\"\") { |s, x| s + x }", "A.max_by(&:size)", "A.grep(/a/)", "A.grep_v(/a/)",
              "A.map { |x| x.bytes.sum }", "A.pack(\"A3\" * A.size)", "A.push(A.join)", "A.unshift(A.first.to_s + \"k\")",
              "A.map! { |x| +x }", "A.first.to_s.concat(\"q\")", "A.each_with_index { |x, i| A[i] = x + i.to_s }"],
    "sym" => ["A.map(&:to_s)", "A.map(&:size)", "A.sort_by(&:to_s)", "A.map(&:to_proc).size", "A.map(&:inspect)",
              "A.join(\"-\").to_sym", "A.each_with_index.to_h"],
    "nested" => ["A.each { |x| x << 0 }", "A.first.push(9) unless A.empty?", "A.last.clear unless A.empty?",
                 "A.push(B.flatten)", "A.map(&:size)", "A.map(&:sum)", "A.sum([])", "A.to_h { |x| [x.size, x] }",
                 "A.flatten.sum", "A.flatten.sort", "A.map(&:dup)", "A.map!(&:dup)", "A.each { |x| x.shift }",
                 "A.dig(0, 0)", "A.sort_by { |x| [x.size, x] }", "A.each_with_index { |x, i| x.unshift(i) }",
                 "A.push(A.first) unless A.empty?", "A.first.equal?(A.last)", "A.first.equal?(B.first)",
                 "A.flat_map { |x| x }", "A.inject([]) { |s, x| s.concat(x) }", "A.map(&:first)", "A.map(&:last)",
                 "A.each { |x| x.push(x.size) if x.size < 12 }", "B.each { |x| x.pop }", "A.map(&:frozen?)"],
    "mixed" => ["A.compact.map(&:to_s)", "A.map(&:class)", "A.grep(Integer)", "A.grep(String)", "A.grep_v(nil)",
                "A.select { |x| x.is_a?(Numeric) }.sum", "A.map { |x| x.is_a?(Array) ? x.size : x }",
                "A.flatten.compact", "A.map(&:nil?)", "A.map(&:frozen?)", "A.partition(&:nil?)", "A.to_a.flatten(1)",
                "A.map { |x| x.inspect }.join(\" \")", "A.count(&:nil?)", "A.find { |x| x.is_a?(String) }"],
    "nilgap" => ["A.compact.sum", "A.map(&:to_i)", "A.map(&:nil?)", "A.count(&:nil?)", "A.index(&:nil?)",
                 "A.compact.max", "A.compact.sort", "A.map { |x| x || 0 }", "A.map! { |x| x || 7 }",
                 "A.each_with_index { |x, i| A[i] = i if x.nil? }", "A.fill(nil, I, N)", "A.push(nil)",
                 "A.unshift(nil)", "A[I] ||= 5", "A.compact.size == A.size", "A.partition(&:nil?)",
                 "A[A.size + N] = V", "A.insert(A.size + N, V)", "A.fill(nil)", "A.sum { |x| x.to_i }"],
  }.freeze

  # The initial values of an array kind: literals of the sizes capacities
  # start and change at, and the constructors.
  def self.array_inits(v, name)
    lit = ->(n) { ->(g) { [array_lit(g, v, n), array_lit(g, v, g.int(0..3))] } }
    inits = [0, 0, 1, 2, 3, 4, 7, 8, 9, 15, 16, 17, 31, 32, 33].map { |n| lit.call(n) }
    inits << ->(g) { ["Array.new(#{g.int(0..17)}, #{v.call(g)})", "[]"] }
    inits << ->(g) { ["[#{v.call(g)}] * #{g.int(0..17)}", array_lit(g, v, 2)] }
    inits << ->(g) { ["Array.new(#{g.int(0..9)}) { #{v.call(g)} }", "[]"] }
    inits << ->(g) { ["[]", "Array.new(#{g.int(1..9)}) { #{v.call(g)} }"] }
    case name
    when "int"
      inits << ->(g) { ["(1..#{g.int(0..33)}).to_a", "[]"] }
      inits << ->(g) { ["Array.new(#{g.int(0..33)}) { |i| i * 3 }", "[0]"] }
      inits << ->(g) { ["#{g.int(0..33)}.times.to_a", "[5, 6]"] }
    when "nilgap"
      inits << ->(g) { ["Array.new(#{g.int(0..17)})", "[nil, 1]"] }
      inits << ->(g) { ["[nil] * #{g.int(0..9)}", "[]"] }
    when "str"
      inits << ->(g) { ["%w[a b c d e f g h i].first(#{g.int(0..9)})", "[]"] }
      inits << ->(g) { ["Array.new(#{g.int(0..9)}) { |i| \"s\#{i}\" }", "[+\"m\"]"] }
      inits << ->(g) { ["\"a b c d e f g h\".split.first(#{g.int(0..8)})", "[]"] }
    end
    inits
  end

  ARRAY_ELEMENTS.each do |name, (v, f, pr, c, ok)|
    kind "array_#{name}", family: "array",
         inits: array_inits(v, name),
         ops: (ARRAY_OPS + ARRAY_EXTRA.fetch(name)).uniq { |o| o.is_a?(Array) ? o[0] : o },
         draws: {
           "V" => v, "I" => ARRAY_INDEX, "R" => ARRAY_RANGE,
           "N" => ->(g) { g.int(0..4) }, "M" => ->(g) { g.int(1..4) },
           "L" => ->(g) { array_lit(g, v, g.int(0..4)) },
           # a body's own V is a value of the kind
           "F" => ->(g) { g.pick(f).gsub(/\bV\b/) { v.call(g) } },
           "P" => ->(g) { g.pick(pr).gsub(/\bV\b/) { v.call(g) } },
           "C" => ->(g) { g.pick(c).gsub(/\bV\b/) { v.call(g) } },
         },
         invariant: ->(a, b) { a.is_a?(Array) && b.is_a?(Array) && a.all?(&ok) && b.all?(&ok) }
  end
end
