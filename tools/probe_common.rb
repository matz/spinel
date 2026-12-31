# The runner the generated-case probes share (tools/call_binding_probe.rb,
# tools/value_flow_probe.rb): a covering array of a generator's factors, the
# cases run in batches under CRuby and under spinel, the differences split to
# the case that carries them, confirmed alone, reduced and reported.
#
# A generator is a module answering FACTORS ([name, levels] pairs, the first
# level of each its simplest), NAMES, SIMPLEST, GeneratorError, render(id, row) (a Case of the levels it realized, which render
# back to the same program), covering_cases(t, seed, tries, only, also), cases(rows),
# pinned_cases(rows, only), pins(spec), factor_list(spec),
# random_rows(n, seed), program(cases) (each case's lines under a heading
# `# case <id>:`), flags(cases) and shape(case), and
# optionally diff_kind(want, got, case), random_cases(n, seed, only) (its
# cases for --random, in place of pinned_cases of random_rows), FIXED
# (factors a reduction never steps). A probe names,
# beside it, the lines CRuby prints when a generated program reads a name
# it does not define. Covering gives a generator all but render, program,
# flags and shape from its FACTORS.
#
# A program spinel refuses, whose C does not build, that crashes, stops part
# way or runs out of time is split until one case carries the failure. The
# cases the failure names are tried alone first: those its diagnostics' lines
# are in (a C error's through spinel's #line map), or the first one it did
# not finish (for a crash or a timeout, as the program prints on a terminal,
# which loses no buffered lines). When they show the failure, the others are
# split in halves without them; else, and when no case is named, the program
# is split in halves. A difference seen in a program is confirmed on
# its case alone (unless --no-confirm takes it as the case's own: a run in
# which many cases differ spends most of its time confirming them). A
# failure no single case carries (two cases that only fail together) is
# kept as an `interaction`, with the program that showed it.
#
# Each finding is then reduced: one factor at a time steps toward its
# simplest level for as long as the case alone still makes the same kind of
# difference (for a case that does not build, asked of a build that stops at
# the C compiler's checks). The findings of a run are reduced simplest first, a few at a
# time; a finding that makes the same kind of difference as one reduced
# before it and takes every level that one still needs is taken to be that
# bug again and is not reduced itself -- it is listed under that finding's
# shape, its own program kept apart (DIR/<label>/absorbed/). That shortcut is
# a judgement, not a proof, and the summary says how many findings it
# absorbed. A reduction that runs out of steps says so.
#
# What counts as a finding follows the compiler's own contract. Ruby that
# does not parse is no case. An exception CRuby raises is part of the
# expected answer: spinel has to raise the same one. Spinel may refuse a
# program at compile time, naming the construct ("unsupported ...") rather
# than compile it wrong -- docs/limitations.md counts that a gap -- so a
# refusal (label compile-error) is reported in the `refused` tier. A
# difference docs/limitations.md describes as the answer on purpose (a
# probe's DOCUMENTED list) is reported in the `documented` tier, citing it.
# Everything else that differs is `wrong`: another answer, exception, order of
# evaluation or exit status (output-diff), C that does not build (link-error:
# the compiler should have refused), a compiler that fails without naming a
# construct (compiler-failure), a crash, a timeout, an interaction.
#
# --modes runs the same cases with collector checks or compiler settings
# from MODES. Compare each mode to the plain build so existing differences
# from CRuby remain separate. See tools/README.md.
#
# Output, under DIR (the tool writes only its own files there, will not take
# a directory holding others, and runs one at a time in it): summary.txt
# (coverage, findings by tier and label, the failure rate of every factor
# level, the findings in families by the difference they make and in shapes
# by the factors they need) and <label>/case_<id>.rb, each finding's reduced
# case as a program of its own, with CRuby's answer and spinel's in a comment
# above it.
#
# Exit status: 0 no wrong answer, 1 a wrong answer, 4 the tool's own error.
# (A run is many programs, so unlike `spinel diff` one status summarizes it.)

require "fileutils"
require "rbconfig"
require "tmpdir"

module ProbeCommon
  MODE_LABELS = %w[gc-root gc-barrier mode-diff].freeze
  WRONG = (%w[output-diff link-error compiler-failure crash timeout interaction] + MODE_LABELS).freeze
  LABELS = (WRONG + %w[compile-error]).freeze
  # The ways of running a program beside the plain one (--modes). `env`: the
  # binary of the plain run again, in that environment, given `slower` times
  # the plain run's time. `build`: built again with those compiler flags
  # (:nodecide stands for --decisions=<an empty file>) and run as the plain
  # run is.
  MODES = {
    "gcstress" => { env: { "SPINEL_GC_STRESS" => "2", "SPINEL_GC_VERIFY" => "1" }, slower: 10 },
    "gcgen" => { env: { "SPINEL_GC_MINOR" => "1", "SPINEL_GC_VERIFY_GEN" => "1", "SPINEL_GC_STRESS" => "1" }, slower: 4 },
    "nodecide" => { build: :nodecide },
    "O0" => { build: %w[-O 0] },
  }.freeze
  # what a run that is not a mode's must not inherit
  MODE_VARS = %w[SPINEL_GC_STRESS SPINEL_GC_VERIFY SPINEL_GC_MINOR SPINEL_GC_VERIFY_GEN SPINEL_GC_SLAB].freeze
  GC_ROOT_REPORT = /SPINEL_GC_STRESS: the mark reached a freed slot|\*\*\* SPINEL_GC_VERIFY: [^\n]*/
  GC_BARRIER_REPORT = /GC (?:generational|frozen generation) check: [^\n]*/
  # A compiler diagnostic's location, which moves as a case shrinks.
  LOCATION = /\A\S+\.(?:rb|c|h):\d+(?::\d+)?: /

  # `at`: for a program that does not build, the cases its diagnostics name;
  # for one a mode answers otherwise, the cases whose lines differ. `shown`:
  # that mode's lines, by case; `plain`: the plain run's.
  Outcome = Struct.new(:label, :detail, :lines, :status, :stderr, :at, :shown, :plain)
  Finding = Struct.new(:c, :label, :detail, :want, :got, :kind, :program, :absorbed, :stopped, :name) do
    # the file a finding is written to: its case's, or an interaction's own
    def file = name || "case_#{c.id}"
  end

  # The covering array of a generator's FACTORS, for a generator module to
  # extend: it calls the generator's render.
  module Covering
    Case = Struct.new(:id, :realized, :src)

    # Rows covering every `t`-way combination of levels of FACTORS in
    # `uncovered` (all of them when nil), by AETG's greedy construction: each
    # row is the best of a few candidates, each candidate built factor by
    # factor in a random order, each factor taking the level that covers the
    # most combinations not yet covered with the factors already set.
    def covering_array(t, seed, candidates = 5, uncovered = nil)
      rng = Random.new(seed)
      k = self::FACTORS.size
      sizes = self::FACTORS.map { |_, l| l.size }
      tuples = (0...k).to_a.combination(t).to_a
      tindex = tuples.each_with_index.to_h
      uncovered = (uncovered || all_tuples(t)).dup
      # sampled with lazy deletion: a Hash has no random access
      pool = uncovered.keys
      rows = []
      until uncovered.empty?
        best = nil
        best_gain = -1
        candidates.times do
          row = Array.new(k)
          # start from a combination still uncovered, so every row gains
          j = rng.rand(pool.size)
          until uncovered.key?(pool[j])
            pool[j] = pool.last
            pool.pop
            j = rng.rand(pool.size)
          end
          ti, ls = unkey(pool[j], t)
          tuples[ti].each_with_index { |f, x| row[f] = ls[x] }
          (0...k).to_a.shuffle(random: rng).each do |f|
            next if row[f]
            set = (0...k).select { |g| row[g] }
            best_l = nil
            best_n = -1
            (0...sizes[f]).to_a.shuffle(random: rng).each do |l|
              n = 0
              set.combination(t - 1) do |others|
                tu = (others + [f]).sort
                n += 1 if uncovered[key(tindex[tu], tu.map { |g| g == f ? l : row[g] })]
              end
              if n > best_n
                best_n = n
                best_l = l
              end
            end
            row[f] = best_l
          end
          gain = tuples.each_with_index.count { |tu, i| uncovered[key(i, tu.map { |f| row[f] })] }
          if gain > best_gain
            best_gain = gain
            best = row
          end
        end
        tuples.each_with_index { |tu, i| uncovered.delete(key(i, tu.map { |f| best[f] })) }
        rows << best
      end
      rows.map { |r| self::NAMES.each_with_index.to_h { |f, i| [f, self::FACTORS[i][1][r[i]]] } }
    end

    # Every `t`-way combination of levels, as the keys covering_array uses;
    # with `sel`, only those of the factor tuples it numbers.
    def all_tuples(t, sel = nil)
      sizes = self::FACTORS.map { |_, l| l.size }
      h = {}
      (0...self::FACTORS.size).to_a.combination(t).each_with_index do |tu, i|
        next if sel && !sel.include?(i)
        tu.map { |f| (0...sizes[f]).to_a }.reduce([[]]) { |acc, ls| acc.product(ls).map { |a, l| a + [l] } }.each do |ls|
          h[key(i, ls)] = true
        end
      end
      h
    end

    # The `t`-way combinations the realized levels of `cases` take; with
    # `sel`, only those of the factor tuples it numbers.
    def tuples_of(cases, t, sel = nil)
      idx = self::FACTORS.map { |_, l| l.each_with_index.to_h }
      combos = (0...self::FACTORS.size).to_a.combination(t).each_with_index.to_a
      combos.select! { |_, i| sel.include?(i) } if sel
      h = {}
      cases.each do |c|
        lv = self::NAMES.each_with_index.map { |f, i| idx[i][c.realized[f]] }
        combos.each { |tu, i| h[key(i, tu.map { |f| lv[f] })] = true }
      end
      h
    end

    # Cases for every `t`-way combination some case takes. The covering
    # array's rows ask for levels; a combination they asked for and no case
    # took is then tried from up to `tries` rows with its levels fixed --
    # random ones, and the realized levels of the cases that take the most of
    # them -- and the first case that takes it joins. Smaller combinations go
    # first, and a combination is tried only when every one of its parts is
    # taken. Answers the cases, how many combinations there are, and how many
    # the cases take.
    #
    # With `only`, every case takes its levels (see pinned_cases), and the
    # combinations are those that agree with them.
    #
    # `also` names factors whose 3-way combinations some bugs need and pairs
    # do not promise (a call that fails only on a receiver held one way and
    # read back another): at a strength below 3, the combinations of every
    # three of them are then added the same way, on top of the covering
    # array, without asking every factor for them. The answer then also
    # counts those: [cases, want, got, want3, got3].
    def covering_cases(t, seed, tries = 100, only = {}, also = [])
      cases = pinned_cases(covering_array(t, seed), only)
      rng = Random.new(seed)
      want = got = nil
      (1..t).each do |s|
        combos = (0...self::FACTORS.size).to_a.combination(s).to_a
        want = wanted(combos, s, only)
        got = take(cases, combos, s, want, rng, tries, only)
      end
      return [cases, want.size, want.count { |kk, _| got.key?(kk) }] if also.size < 3 || t >= 3
      idx = also.map { |f| self::NAMES.index(f) or raise ArgumentError, "no factor #{f.inspect}" }.sort
      # a triple is tried only when its pairs are taken, so at strength 1 the
      # pairs of the selected factors go first
      if t < 2
        all2 = (0...self::FACTORS.size).to_a.combination(2).to_a
        sel2 = idx.combination(2).map { |tu| all2.index(tu) }
        take(cases, all2, 2, wanted(all2, 2, only, sel2), rng, tries, only, sel2)
      end
      all = (0...self::FACTORS.size).to_a.combination(3).to_a
      sel = idx.combination(3).map { |tu| all.index(tu) }
      want3 = wanted(all, 3, only, sel)
      got3 = take(cases, all, 3, want3, rng, tries, only, sel)
      # the cases the triples added can take requested combinations too
      got = tuples_of(cases, t)
      [cases, want.size, want.count { |kk, _| got.key?(kk) }, want3.size, want3.count { |kk, _| got3.key?(kk) }]
    end

    # The `s`-way combinations of levels (of the factor tuples `combos`,
    # those `sel` numbers when given) that agree with `only`.
    def wanted(combos, s, only, sel = nil)
      want = all_tuples(s, sel)
      return want if only.empty?
      want.reject do |kk, _|
        ti, ls = unkey(kk, s)
        combos[ti].each_with_index.any? do |f, x|
          only.key?(self::NAMES[f]) && self::FACTORS[f][1][ls[x]] != only[self::NAMES[f]]
        end
      end
    end

    # Adds to `cases` a case for each combination of `want` no case takes
    # yet (covering_cases), and answers the combinations the cases take (of
    # the factor tuples `sel` numbers, when given).
    def take(cases, combos, s, want, rng, tries, only, sel = nil)
      got = tuples_of(cases, s, sel)
      parts = s > 1 ? tuples_of(cases, s - 1) : {}
      part_index = (0...self::FACTORS.size).to_a.combination(s - 1).each_with_index.to_h
      want.each_key do |kk|
        next if got.key?(kk)
        ti, ls = unkey(kk, s)
        fs = combos[ti]
        next if s > 1 && (0...s).any? do |x|
          parts[key(part_index[fs[0...x] + fs[(x + 1)..]], ls[0...x] + ls[(x + 1)..])].nil?
        end
        fixed = fs.each_with_index.to_h { |f, x| [self::NAMES[f], self::FACTORS[f][1][ls[x]]] }
        from = nil
        tries.times do |n|
          if n.odd?
            from ||= begin
              near = cases.group_by { |c| fixed.count { |f, l| c.realized[f] == l } }
              near.delete(0)
              near.empty? ? [] : near[near.keys.max]
            end
          end
          base = n.odd? && !from.empty? ? from[rng.rand(from.size)].realized : random_row(rng)
          c = render(cases.last.id + 1, base.merge(fixed).merge(only))
          next unless fixed.merge(only).all? { |f, l| c.realized[f] == l }
          cases << c
          got.merge!(tuples_of([c], s, sel))
          parts.merge!(tuples_of([c], s - 1)) if s > 1
          break
        end
      end
      got
    end

    # The factors a spec such as "alias_op,alias_way,recv" names (none for
    # an empty one).
    def factor_list(spec)
      spec.split(",").map do |f|
        self::NAMES.find { |n| n.to_s == f } or raise ArgumentError, "no factor #{f.inspect}"
      end
    end

    # The levels a spec such as "name_clash=sibling,seed=poly" pins.
    def pins(spec)
      spec.split(",").to_h do |pair|
        f, l = pair.split("=", 2)
        levels = self::FACTORS.to_h[f.to_s.to_sym] or raise ArgumentError, "no factor #{f.inspect}"
        level = levels.find { |x| x.to_s == l } or raise ArgumentError, "#{f} has no level #{l.inspect}"
        [f.to_sym, level]
      end
    end

    # The cases of `rows` with the levels of `only` pinned, numbered from
    # `first + 1`, to ask one level's combinations without a whole run: a
    # row that does not take them once rendered, or takes the levels of a
    # case before it, is left out.
    def pinned_cases(rows, only, first = 0)
      return cases(rows, first) if only.empty?
      seen = {}
      got = rows.each_with_object([]) do |row, out|
        c = render(first + out.size + 1, row.merge(only))
        next if seen[c.realized] || only.any? { |f, l| c.realized[f] != l }
        seen[c.realized] = true
        out << c
      end
      raise ArgumentError, "no case takes #{only.map { |f, l| "#{f}=#{l}" }.join(",")}" if got.empty?
      got
    end

    def key(ti, ls)
      ls.reduce(ti) { |acc, l| acc * 64 + l }
    end

    def unkey(kk, t)
      ls = []
      t.times { ls.unshift(kk % 64); kk /= 64 }
      [kk, ls]
    end

    def random_row(rng)
      self::FACTORS.to_h { |f, l| [f, l[rng.rand(l.size)]] }
    end

    def random_rows(n, seed)
      rng = Random.new(seed)
      Array.new(n) { random_row(rng) }
    end

    # The cases of `rows`, numbered from `first + 1`.
    def cases(rows, first = 0)
      rows.each_with_index.map { |row, j| render(first + j + 1, row) }
    end

    # The factors where `c` is not at its simplest level, as the probe names
    # a finding's shape.
    def shape(c)
      self::NAMES.reject { |f| c.realized[f] == self::SIMPLEST[f] }.map { |f| "#{f}=#{c.realized[f]}" }.join(" ")
    end
  end

  module_function

  # A run given up because the probe stopped (Probe#stop).
  class Stopped < StandardError; end

  # Runs `argv` to its end, or for `timeout` seconds, or until `stop`
  # answers true. Answers [status, timed out]; a stopped run raises Stopped.
  # A run that does not end is killed with what it started: it runs in a
  # process group of its own, since spinel runs the C compiler through a
  # shell, and killing spinel alone left the compiler running. It reads
  # `input`, nothing unless a file is named.
  def run_timed(argv, timeout, out_path, err_path, stop = nil, input: File::NULL, env: {})
    raise Stopped if stop&.call
    # one path for both streams is opened once: two opens keep two offsets,
    # and each stream writes over the other's lines
    redirect = out_path == err_path ? { [:out, :err] => out_path } : { out: out_path, err: err_path }
    pid = Process.spawn(env, *argv, in: input, pgroup: true, **redirect)
    deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + timeout
    loop do
      got, status = Process.waitpid2(pid, Process::WNOHANG)
      return [status, false] if got
      stopped = stop&.call
      if stopped || Process.clock_gettime(Process::CLOCK_MONOTONIC) > deadline
        Process.kill("KILL", -pid) rescue nil
        Process.waitpid2(pid)
        raise Stopped if stopped
        return [nil, true]
      end
      sleep 0.02
    end
  end

  # What `argv` prints on a terminal, run to its end or for `timeout`
  # seconds; a stopped run raises Stopped. It leads a session of its own, so
  # a run that does not end is killed with what it started.
  def run_on_tty(argv, timeout, stop = nil, env: {})
    raise Stopped if stop&.call
    # not at the top: Windows' Ruby has no pty, and the build's generators load this file
    require "pty"
    out = +""
    r, w, pid = PTY.spawn(env, *argv, in: File::NULL)
    deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + timeout
    begin
      until (left = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)) <= 0 || stop&.call
        next unless r.wait_readable([left, 0.1].min)
        got = r.read_nonblock(1 << 16, exception: false)
        break if got.nil?
        out << got if got.is_a?(String)
      end
    rescue Errno::EIO, EOFError
      nil # the program ended
    end
    Process.kill("KILL", -pid) rescue nil
    Process.waitpid2(pid)
    raise Stopped if stop&.call
    out
  ensure
    r&.close
    w&.close
  end

  # The lines of a run, grouped by the case id each begins with.
  def by_case(text)
    h = Hash.new { |hh, k| hh[k] = [] }
    text.each_line do |l|
      id, rest = l.chomp.split(" ", 2)
      h[id.to_i] << rest.to_s if id =~ /\A\d+\z/
    end
    h
  end

  # The top-level elements of an Array's inspect, or nil for anything else.
  def elements(s)
    return nil unless s.start_with?("[") && s.end_with?("]")
    out = [+""]
    depth = 0
    quote = false
    s[1...-1].each_char do |ch|
      quote = !quote if ch == "\""
      depth += 1 if !quote && "[{(".include?(ch)
      depth -= 1 if !quote && "]})".include?(ch)
      if ch == "," && depth.zero? && !quote
        out << +""
      else
        out[-1] << ch
      end
    end
    out.map(&:strip)
  end

  # What kind of difference answer line `g` is from `w`, stable while a case
  # shrinks: a raise CRuby has and spinel lacks, the reverse, another class
  # or message, or another value (and the first place in the answer it
  # differs, named `word`@N). Nil when the answers are the same.
  def answer_kind(w, g, word)
    return nil if same_answer?(w, g)
    err = ->(r) { r[/\A([A-Z][\w:]*): /, 1] }
    we = err.call(w)
    ge = err.call(g)
    return "no-raise(#{we})" if we && !ge
    return "spurious-raise(#{ge})" if ge && !we
    return "raise-class(#{we}->#{ge})" if we && we != ge
    return "raise-message(#{we})" if we && w != g
    return nil if w == g
    wv = elements(w)
    gv = elements(g)
    at = wv && gv ? (0...[wv.size, gv.size].max).find { |x| wv[x] != gv[x] } : nil
    at ? "#{word}@#{at}" : word
  end

  # CRuby names the operands of a comparison that fails in the order it
  # compared them -- the class of one, then the other by its inspect when it
  # is nil, true, false, an Integer, a Float or a Symbol, else by its class
  # -- and a sort's order is its platform's qsort's: on Linux `[1, nil,
  # 1].sort` says "comparison of Integer with nil failed" and then
  # "comparison of NilClass with 1 failed". Two lines of such an exception
  # (`<Class>: <message>`, as the generators print one they rescue) are one
  # answer when they raise the same class, name the same pair either way
  # round and agree in the rest; a value that only reads like the message
  # is compared as it is.
  CMP_FAILED = /\A([A-Z][\w:]*): comparison of (\S+) with (.+?) failed/

  def same_answer?(w, g)
    return true if w == g
    wm = w.match(CMP_FAILED)
    gm = g.match(CMP_FAILED)
    return false unless wm && gm && wm[1] == gm[1] && wm.post_match == gm.post_match
    operand_class(wm[3]) == gm[2] && operand_class(gm[3]) == wm[2]
  end

  # The lines of two runs, the same answer line by line.
  def same_answers?(want, got)
    want.size == got.size && want.zip(got).all? { |w, g| same_answer?(w, g) }
  end

  # The class of an operand as a failed comparison names it.
  def operand_class(s)
    case s
    when "nil" then "NilClass"
    when "true" then "TrueClass"
    when "false" then "FalseClass"
    when /\A-?\d+\z/ then "Integer"
    when /\A-?(?:\d+\.\d+(?:e[+-]\d+)?|Infinity)\z|\ANaN\z/ then "Float"
    when /\A:/ then "Symbol"
    else s
    end
  end

  # The kind of a difference in the number of lines, or nil when both have
  # as many.
  def count_kind(want, got)
    return "no-answer" if got.nil? || got.empty?
    return "extra-answer" if got.size > want.size
    return "missing-answer" if got.size < want.size
    nil
  end

  # A refusal or C error in words that do not change as a case shrinks, or
  # as it shares a program with others: a name the compiler numbers (`p1`,
  # and `B2_72_p1` for the same parameter in a larger program) is `#`.
  def error_kind(detail)
    detail.sub(/\Aspinel: /, "").sub(LOCATION, "").gsub(/node \d+/, "node N").gsub(/\b(?:[a-z_]|B\d+_)\w*\d\b/, "#")
          .sub(/ \(\w+Node.*\z/, "").sub(/ recv=.*\z/, "")[0, 100]
  end

  class Probe
    attr_reader :findings

    # `documented`: the differences docs/limitations.md gives as the answer
    # on purpose, each
    #   { doc: "limitations.md, \"<section>\": <what it says>",
    #     when: ->(r) { <the case's realized levels> }, answer: /<spinel's line>/ }
    # `undefined`: CRuby's line for a name the generator's programs read and
    # do not define, which makes the program wrong, not spinel. `keep`: the
    # work dir is kept, binaries included. `confirm`: a difference in a
    # program that ran to its end is confirmed on its case alone; without it
    # the difference is taken as the case's own (--no-confirm). `modes`: the
    # names of MODES every program is also run in.
    def initialize(gen, spinel, ruby, timeout, dir, documented, undefined, keep = false, confirm = true, modes = [])
      @gen = gen
      @modes = modes
      # with modes, no run inherits the collector's variables
      @plain_env = modes.empty? ? {} : MODE_VARS.to_h { |v| [v, nil] }
      @confirm = confirm
      @spinel = spinel
      @ruby = ruby
      @timeout = timeout
      @dir = dir
      @documented = documented
      @undefined = undefined
      @keep = keep
      @findings = []
      @lock = Mutex.new
      @seq = 0
      @stopped = false
      @halt = -> { @stopped }
      @failure = nil
      @judged = {}
    end

    # Stops the probe: every run in flight is killed, and it and every
    # later one raise Stopped.
    def stop
      @stopped = true
    end

    # A thread of the probe's, running the block. The first one to fail
    # stops the probe, so the others end at their next run instead of
    # writing findings and scratch files while the failure is reported and
    # the work directory removed.
    def start
      Thread.new do
        yield
      rescue Stopped
        nil
      rescue StandardError => e
        @lock.synchronize { @failure ||= e }
        stop
        nil
      end
    end

    # Waits for `threads` of #start, then raises the first failure of any.
    # An interrupt, which reaches the main thread only, stops them first:
    # they run in process groups of their own, which the terminal's
    # interrupt does not reach.
    def finish(threads)
      begin
        threads.each(&:join)
      ensure
        if threads.any?(&:alive?)
          stop
          threads.each(&:join)
        end
      end
      raise @failure if @failure
    end

    def scratch(tag)
      n = @lock.synchronize { @seq += 1 }
      File.join(@dir, "#{tag}_#{n}")
    end

    # CRuby's lines for `cases`, by id.
    def expected(cases)
      base = scratch("ref")
      File.write(base + ".rb", @gen.program(cases))
      status, timed_out = ProbeCommon.run_timed([@ruby, "-W0", base + ".rb"], @timeout, base + ".out", base + ".err",
                                                @halt)
      raise "CRuby did not run #{base}.rb to its end" if timed_out || !status.success?
      out = File.read(base + ".out")
      if (bad = out[@undefined])
        raise @gen::GeneratorError, "a generated program reads a name it does not define (#{bad})"
      end
      ProbeCommon.by_case(out)
    end

    # Spinel's outcome for `cases` as one program. `check_only` stops the
    # build at the C compiler's checks (spinel's own `cc`, -fsyntax-only),
    # and a program that passes them is "built", not run: one that spinel
    # refuses, or whose C has an error, fails as the full build does.
    def spinel(cases, check_only = false)
      base = scratch("sp")
      spinel_run(cases, check_only, base)
    ensure
      # A run builds thousands of programs, and a binary is a few MB: each
      # goes as soon as it has run, unless --keep asked for the work dir
      FileUtils.rm_f(base + ".bin") if base && !@keep
    end

    def spinel_run(cases, check_only, base)
      src = @gen.program(cases)
      File.write(base + ".rb", src)
      argv = [@spinel, *@gen.flags(cases), *(check_only ? ["--cc=cc -fsyntax-only"] : []), base + ".rb",
              "-o", base + ".bin"]
      status, timed_out = ProbeCommon.run_timed(argv, 600, base + ".build", base + ".build", @halt)
      build = File.read(base + ".build")
      unless !timed_out && status.success?
        # C that does not build first: its diagnostics can quote generated C
        # that says "unsupported". A refusal is the compiler's own line naming
        # the construct at a Ruby line, or its tally of them. Two say "<the
        # construct> is not supported" instead (a block's splat parameter
        # where a lowering takes none, a Struct::Name constant path).
        refusal = /^spinel: (?:(?:\S+\.rb:\d+: )?unsupported |\S+\.rb:\d+: .* is not supported)/
        tally = /\d+ refusals?, nothing written/
        label = if !timed_out && status.signaled? then "compiler-failure"
                elsif build.include?("C compilation failed") then "link-error"
                elsif build.match?(refusal) || build.match?(tally) then "compile-error"
                else "compiler-failure"
                end
        # Under a tally every line of the compiler's at a Ruby line is a
        # refusal, whether or not it says "unsupported", and the first one is
        # the failure: the tally counts the program's refusals, so it changes
        # as the program is split and would not name what its parts show.
        refusal = /^spinel: (?:\S+\.rb:\d+: |unsupported )/ if build.match?(tally)
        first = build.lines.find { |l| l.include?("error:") || l.match?(refusal) }
        first ||= if timed_out then "spinel ran past 600s"
                  elsif status.signaled? then "spinel died of SIG#{Signal.signame(status.termsig)}"
                  else build.lines.last.to_s
                  end
        # a refusal names its Ruby line, and a C error names one through
        # spinel's #line map
        at = build.lines.filter_map do |l|
          next unless l.include?("error:") || l.match?(refusal)
          m = l.match(/\A(?:spinel: )?(\S+\.rb):(\d+):/)
          case_at(cases, src, m[2].to_i) if m && File.basename(m[1]) == File.basename(base + ".rb")
        end
        return Outcome.new(label, first.strip.sub(LOCATION, ""), nil, nil, nil, at.uniq)
      end
      return Outcome.new("built", "") if check_only
      status, timed_out = ProbeCommon.run_timed([base + ".bin"], @timeout, base + ".out", base + ".err", @halt,
                                                env: @plain_env)
      if timed_out || status.signaled?
        # what the program printed to a file is lost with the buffer it was
        # in; on a terminal, which flushes each line, it shows the case the
        # program stopped in
        lines = ProbeCommon.by_case(ProbeCommon.run_on_tty([base + ".bin"], @timeout, @halt, env: @plain_env)) if cases.size > 1
        return Outcome.new("timeout", "no answer after #{@timeout}s", lines) if timed_out
        return Outcome.new("crash", "SIG#{Signal.signame(status.termsig)}", lines)
      end
      plain = Outcome.new("ran", "", ProbeCommon.by_case(File.read(base + ".out")), status.exitstatus,
                          File.read(base + ".err"))
      # the first mode that answers otherwise is the program's outcome: the
      # split to a case, its confirmation alone and the reduction then ask
      # for that mode's difference as they ask for any other failure
      @modes.each do |name|
        o = mode_run(cases, base, plain, name) or next
        o.plain = plain.lines
        return o
      end
      plain
    end

    # The program of `cases` (built as base.bin, whose plain run is `plain`)
    # in mode `name`: nil when it answers as the plain run does, else the
    # outcome under the mode's label.
    def mode_run(cases, base, plain, name)
      mode = MODES.fetch(name)
      bin = base + ".bin"
      if mode[:build]
        bin = base + ".#{name}.bin"
        flags = mode[:build] == :nodecide ? ["--decisions=#{no_decisions}"] : mode[:build]
        argv = [@spinel, *@gen.flags(cases), *flags, base + ".rb", "-o", bin]
        log = base + ".#{name}.build"
        status, timed_out = ProbeCommon.run_timed(argv, 600, log, log, @halt)
        unless !timed_out && status.success?
          line = File.read(log).lines.find { |l| l.include?("error:") || l.start_with?("spinel: ") }
          return Outcome.new("mode-diff", "#{name}: does not build: #{line.to_s.strip.sub(LOCATION, "")}", nil, nil, nil, [])
        end
      end
      out = base + ".#{name}.out"
      err = base + ".#{name}.err"
      limit = @timeout * mode.fetch(:slower, 1)
      status, timed_out = ProbeCommon.run_timed([bin], limit, out, err, @halt, env: @plain_env.merge(mode.fetch(:env, {})))
      stderr = File.binread(err).force_encoding("UTF-8").scrub
      lines = ProbeCommon.by_case(File.binread(out).force_encoding("UTF-8").scrub)
      differ = cases.reject { |c| lines[c.id] == plain.lines[c.id] }
      label, detail =
        if (m = stderr[GC_ROOT_REPORT]) then ["gc-root", m.sub(/\A\*\*\* /, "").sub(/ \*\*\*\z/, "")]
        elsif (m = stderr[GC_BARRIER_REPORT]) then ["gc-barrier", m.sub(/\d+ (young )?object\(s\)/, "\\1objects")]
        elsif timed_out then ["mode-diff", "no answer after #{limit}s"]
        elsif status.signaled? then ["mode-diff", "SIG#{Signal.signame(status.termsig)}"]
        elsif differ.empty? && status.exitstatus == plain.status then return nil
        else ["mode-diff", differ.empty? ? "exit #{status.exitstatus}, the plain run's #{plain.status}" : "other lines than the plain run's"]
        end
      # a run that stopped names the case it did not finish
      differ = differ.first(1) if timed_out || status&.signaled? || label != "mode-diff"
      Outcome.new(label, "#{name}: #{detail}", nil, nil, nil, differ, lines)
    ensure
      FileUtils.rm_f(bin) if mode && mode[:build] && !@keep
    end

    # The file the nodecide mode names: no decision is in it.
    def no_decisions
      @lock.synchronize do
        @no_decisions ||= File.join(@dir, "no-decisions").tap { |f| File.write(f, "") }
      end
    end

    # The case of `cases` that line `n` of their program `src` is in: the
    # last whose heading (`# case <id>:`, which program(cases) writes above
    # each) comes before it. Nil for a line above the first case.
    def case_at(cases, src, n)
      id = src.lines[0, n].reverse_each.find { |l| l.start_with?("# case ") }.to_s[/\A# case (\d+):/, 1]
      id && cases.find { |c| c.id == id.to_i }
    end

    def record(f)
      @lock.synchronize { @findings << f }
      f
    end

    # What kind of difference `got` is from `want` in case `c`: the
    # generator's own reading of its lines when it has one, else the
    # call-binding probe's (an answer and the order its arguments ran in).
    def diff_kind(want, got, c)
      @gen.respond_to?(:diff_kind) ? @gen.diff_kind(want, got, c) : Probe.diff_kind(want, got)
    end

    # A difference between lines that end in the order their values ran in
    # (`<answer> [1, 2]`): the answer's kind, else "order".
    def self.diff_kind(want, got)
      if (k = ProbeCommon.count_kind(want, got))
        return k
      end
      w, g = want.zip(got).find { |a, b| !ProbeCommon.same_answer?(a, b) }
      return "exit-status" if w.nil?
      split = ->(l) { l =~ /\A(.*) (\[[\d, ]*\])\z/ ? [$1, $2] : [l, ""] }
      wr, wl = split.call(w)
      gr, gl = split.call(g)
      ProbeCommon.answer_kind(wr, gr, "binding") || (wl != gl ? "order" : "other")
    end

    # One case alone: [label, kind, CRuby's lines, spinel's lines, detail].
    # The label is "ran" when the two agree. A case is built alone once: a
    # failing program's split can come back to a case it named as the
    # failure's, and a reduction ends on a case it judged on the way. Under
    # a mode's label a sixth element holds the plain run's lines.
    def judge(c)
      @lock.synchronize { return @judged[c] if @judged.key?(c) }
      verdict = judge_alone(c)
      @lock.synchronize { @judged[c] = verdict }
    end

    def judge_alone(c)
      want = expected([c])[c.id]
      o = spinel([c])
      if o.label == "ran"
        got = o.lines[c.id]
        return ["ran", nil, want, got, ""] if ProbeCommon.same_answers?(want, got) && o.status.zero?
        detail = o.status.zero? ? "" : "exit #{o.status}: #{o.stderr.lines.first.to_s.strip}"
        return ["output-diff", diff_kind(want, got, c), want, got, detail]
      end
      [o.label, ProbeCommon.error_kind(o.detail), want, o.shown && o.shown[c.id], o.detail, o.plain && o.plain[c.id]]
    end

    # The finding of a case a mode answers otherwise whose plain run is wrong
    # as well: that is a difference of its own, which the mode's would hide.
    def plain_too(c)
      l, _, want, _, _, plain = judge(c)
      return [] if !MODE_LABELS.include?(l) || plain.nil? || ProbeCommon.same_answers?(want, plain)
      [record(Finding.new(c, "output-diff", "", want, plain, diff_kind(want, plain, c), nil, []))]
    end

    def documented(f)
      return nil unless f.label == "output-diff"
      line = f.got.to_a.find { |l| !f.want.to_a.include?(l) } || ""
      @documented.find { |d| d[:when].call(f.c.realized) && line.match?(d[:answer]) }
    end

    # Runs `cases` (whose CRuby lines are `want`), splitting a failure that
    # takes the whole program down until one case carries it. Answers the
    # findings it recorded.
    def check(cases, want)
      o = spinel(cases)
      stopped = o.label == "ran" && (!o.status.zero? || cases.any? { |c| o.lines[c.id].empty? && !want[c.id].empty? })
      if o.label == "ran" && !stopped
        cases.reject { |c| ProbeCommon.same_answers?(want[c.id], o.lines[c.id]) }.map do |c|
          unless @confirm
            next record(Finding.new(c, "output-diff", "", want[c.id], o.lines[c.id],
                                    diff_kind(want[c.id], o.lines[c.id], c), nil, []))
          end

          l, k, w, g, det = judge(c)
          record(if l == "ran"
                   interaction(cases, "case #{c.id} differs only beside the other cases of its program",
                               want[c.id], o.lines[c.id])
                 else
                   Finding.new(c, l, det, w, g, k, nil, [])
                 end)
        end
      elsif cases.size == 1
        l, k, w, g, det = judge(cases[0])
        return [] if l == "ran" # the case alone agrees: nothing to report
        [record(Finding.new(cases[0], l, det, w, g, k, nil, []))] + plain_too(cases[0])
      else
        # the parts have to show the failure the whole program showed
        shows = lambda do |f|
          if stopped
            %w[no-answer missing-answer exit-status].include?(f.kind) || %w[crash timeout].include?(f.label)
          else
            # (a part that showed a mode's report of its cases together has
            # shown it: the whole is not filed once more around it)
            (f.label == o.label && ProbeCommon.error_kind(f.detail) == ProbeCommon.error_kind(o.detail)) ||
              (f.label == "interaction" && MODE_LABELS.include?(o.label) && f.detail == "#{o.label}: #{o.detail}")
          end
        end
        # The cases the failure names -- those its diagnostics' lines are in,
        # or the first one a program that stopped did not finish -- are
        # tried alone. Those that show it, or do not build as the program
        # did not, carry it, and the others are split without them: one
        # split instead of one to each. The halves are no larger than a
        # plain split's, since a C compiler's time can grow faster than the
        # program (gcc took over 600s on 50 cases that built in halves).
        named = o.lines ? [cases.find { |c| o.lines[c.id].size < want[c.id].size }].compact : o.at
        carriers = named.filter_map do |c|
          l, k, w, g, det = judge(c)
          f = Finding.new(c, l, det, w, g, k, nil, [])
          f if shows.call(f) || (!o.lines && l == o.label)
        end
        if carriers.any?(&shows)
          return carriers.flat_map { |f| [record(f)] + plain_too(f.c) } + halves(cases - carriers.map(&:c), want)
        end
        found = halves(cases, want)
        # when neither half shows it, it needs cases from both
        return found if found.any?(&shows)
        detail = stopped ? "the program stopped part way" : "#{o.label}: #{o.detail}"
        # (what a mode shows of several cases together keeps the mode's label
        # as its kind: a broken write barrier needs an object old enough,
        # which no case alone makes)
        found + [record(interaction(cases, detail, nil, nil, MODE_LABELS.include?(o.label) ? o.label : "interaction"))]
      end
    end

    # The findings of `cases` checked in two halves (or one, or none, for a
    # case or none): each smaller than `cases`, so a split ends.
    def halves(cases, want)
      h = cases.size / 2
      [cases[0...h], cases[h..]].reject(&:empty?).sum([]) { |part| check(part, want) }
    end

    # A failure the cases of `cases` make only together, filed under its own
    # name: several can start at the same case.
    def interaction(cases, detail, want, got, kind = "interaction")
      name = "interaction_#{@lock.synchronize { @seq += 1 }}_cases_#{cases.first.id}-#{cases.last.id}"
      Finding.new(cases[0], "interaction", detail, want, got, kind, @gen.program(cases), [], nil, name)
    end

    # The cases one step simpler than `c`: a factor at its simplest level, or
    # a count one less. A step the case cannot take renders `c` again and is
    # no step. A generator's FIXED factors (the builtin-row probe's op) are
    # what a case is about, and never step.
    def simpler(c)
      fixed = @gen.const_defined?(:FIXED) ? @gen::FIXED : []
      @gen::NAMES.flat_map do |f|
        next [] if c.realized[f] == @gen::SIMPLEST[f] || fixed.include?(f)
        steps = [@gen::SIMPLEST[f]]
        steps.unshift(c.realized[f] - 1) if c.realized[f].is_a?(Integer) && c.realized[f] > 1
        steps.uniq.map { |l| @gen.render(c.id, c.realized.merge(f => l)) }.reject { |s| s.realized == c.realized }
      end
    end

    # Shrinks one finding while its case alone makes the same difference.
    def shrink(f, budget)
      c = f.c
      evals = 0
      # A case that does not build fails before any code is generated (at
      # spinel's refusal or the C compiler's checks) when a build that stops
      # there fails as it does. Each step then asks that build whether it
      # still fails the same way, and only the case the reduction ends on is
      # built in full.
      same = ->(o) { o.label == f.label && ProbeCommon.error_kind(o.detail) == f.kind }
      quick = %w[compile-error link-error compiler-failure].include?(f.label) && same.call(spinel([f.c], true))
      loop do
        step = simpler(c).find do |s|
          break nil if (evals += 1) > budget
          next same.call(spinel([s], true)) if quick
          l, k, = judge(s)
          l == f.label && k == f.kind
        end
        break unless step
        c = step
      end
      _l, _k, w, g, det = judge(c)
      Finding.new(c, f.label, det.to_s.empty? ? f.detail : det, w, g, f.kind, nil, [], evals > budget)
    end

    # Reduces the findings, simplest first, `jobs` at a time. A finding that
    # makes the same difference as one reduced in an earlier wave, and takes
    # every level that one still needs, is absorbed into it instead.
    def reduce(jobs, budget = 80)
      nondefault = ->(c) { @gen::NAMES.count { |x| c.realized[x] != @gen::SIMPLEST[x] } }
      todo = @findings.reject { |f| f.label == "interaction" || documented(f) }
      todo.each { |f| f.kind ||= f.label == "output-diff" ? diff_kind(f.want, f.got, f.c) : ProbeCommon.error_kind(f.detail) }
      todo.sort_by! { |f| [nondefault.call(f.c), f.c.id] }
      reduced = []
      todo.each_slice(jobs) do |wave|
        runs = wave.map do |f|
          into = reduced.find do |r|
            r.label == f.label && r.kind == f.kind &&
              @gen::NAMES.all? { |x| r.c.realized[x] == @gen::SIMPLEST[x] || r.c.realized[x] == f.c.realized[x] }
          end
          into ? [f, into, nil] : [f, nil, start { shrink(f, budget) }]
        end
        finish(runs.filter_map(&:last))
        runs.each do |f, into, thread|
          if into
            into.absorbed << f
            @findings.delete(f)
          else
            r = thread.value
            @findings[@findings.index(f)] = r
            reduced << r
          end
        end
      end
    end

    def tier(f)
      return "documented" if documented(f)
      WRONG.include?(f.label) ? "wrong" : "refused"
    end

    # A finding's shape: the factors its case needs, or for an interaction
    # the program that needs several cases.
    def shape(f)
      f.label == "interaction" ? "a program of several cases" : @gen.shape(f.c)
    end

    def family(f)
      f.kind && f.kind != f.label ? "#{f.label} #{f.kind}" : f.label
    end

    def note(f)
      n = ["# #{f.label}: case #{f.c.id}: #{shape(f)}"]
      n << "# #{f.kind}" if f.kind && f.kind != f.label
      n << "# #{f.detail}" unless f.detail.to_s.empty? || f.detail == f.kind
      n << "# reduction stopped at its step budget" if f.stopped
      if (d = documented(f))
        n << "# documented: #{d[:doc]}"
      end
      n << "# CRuby:"
      f.want.to_a.each { |l| n << "#   #{l}" }
      if f.got
        n << (MODES.key?(f.detail.to_s[/\A(\w+): /, 1]) ? "# spinel, in that mode:" : "# spinel:")
        f.got.each { |l| n << "#   #{l}" }
      end
      n.join("\n") + "\n"
    end

    def write_findings(out)
      @findings.each do |f|
        d = File.join(out, f.label)
        FileUtils.mkdir_p(d)
        File.write(File.join(d, "#{f.file}.rb"), note(f) + (f.program || @gen.program([f.c])))
        next if f.absorbed.empty?
        FileUtils.mkdir_p(File.join(d, "absorbed"))
        f.absorbed.each do |a|
          File.write(File.join(d, "absorbed", "#{a.file}.rb"),
                     note(a) + "# absorbed into ../#{f.file}.rb\n" + @gen.program([a.c]))
        end
      end
    end

    def weight(fs)
      fs.sum { |f| 1 + f.absorbed.size }
    end

    # Findings by tier and label, and how often each factor level is in a
    # case with a wrong answer, against how often it is in a case at all.
    def summary(cases, bad_ids)
      s = []
      by = @findings.group_by { |f| tier(f) }
      s << "#{cases.size} cases: #{weight(by.fetch("wrong", []))} wrong, #{weight(by.fetch("refused", []))} refused, " \
           "#{weight(by.fetch("documented", []))} documented"
      @findings.group_by { |f| "#{f.label} (#{tier(f)})" }.sort_by { |_, fs| -weight(fs) }.each do |l, fs|
        s << "  #{l}: #{weight(fs)}"
      end
      s << ""
      s << "wrong answers by factor level (cases with one / cases with the level):"
      @gen::FACTORS.each do |f, levels|
        cells = levels.filter_map do |l|
          all = cases.count { |c| c.realized[f] == l }
          next if all.zero?
          format("%s %d/%d", l, cases.count { |c| c.realized[f] == l && bad_ids[c.id] }, all)
        end
        s << "  #{f}: #{cells.join(", ")}"
      end
      s.join("\n") + "\n"
    end

    # The findings by tier, then by the difference they make (a family), then
    # by the factors their reduced case still needs (a shape), most frequent
    # first, each shape with the file of its case. Shapes in one family may
    # be one bug reached several ways or several bugs that answer alike; the
    # reduced cases tell which.
    def groups(out)
      g = @findings.group_by { |f| [tier(f), family(f), shape(f)] }
      s = []
      %w[wrong refused documented].each do |t|
        mine = g.select { |kk, _| kk[0] == t }
        next if mine.empty?
        fams = mine.group_by { |kk, _| kk[1] }
        s << "#{t}: #{fams.size} families, #{mine.size} shapes, #{weight(mine.values.flatten)} cases " \
             "(#{mine.values.flatten.sum { |f| f.absorbed.size }} of them absorbed into an earlier finding)"
        fams.sort_by { |_, shapes| -weight(shapes.flat_map(&:last)) }.each do |fam, shapes|
          s << format("  %-60s %3d cases, %d shapes", fam, weight(shapes.flat_map(&:last)), shapes.size)
          shapes.sort_by { |_, fs| -weight(fs) }.each do |(_t, _f, shape), fs|
            lead = fs.min_by { |f| f.c.src.size }
            s << format("    %3d  %s%s", weight(fs), shape.empty? ? "(every factor at its simplest)" : shape,
                        lead.stopped ? "  (reduction stopped)" : "")
            s << "         #{File.join(out, lead.label, "#{lead.file}.rb")}"
          end
        end
        s << ""
      end
      s.join("\n")
    end
  end

  # A probe's command line: `name` the tool's (tools/<name>.rb), `out` its
  # default --out, `strength` its default --strength, `also` its default
  # --strength3 (the factors whose 3-way combinations are added on top of a
  # pairwise array; covering_cases); `documented` and `undefined` as Probe
  # takes them. Answers the exit status.
  def main(gen, name, argv, out:, strength:, undefined:, documented: [], also: [])
    usage = "usage: ruby tools/#{name}.rb [--strength T | --random N] [--strength3 F,F,F..] [--seed S] " \
            "[--only F=L,..] [--batch B] [--jobs J] [--out DIR] [--timeout SEC] [--keep] [--no-reduce] [--no-confirm] " \
            "[--modes #{MODES.keys.join(",")}]"
    random = nil
    modes = []
    seed = 1
    only = {}
    batch = 50
    jobs = 4
    timeout = 30
    keep = false
    reduce = true
    confirm = true
    args = argv.dup
    begin
      until args.empty?
        case args.shift
        when "--strength" then strength = Integer(args.shift)
        when "--strength3" then also = gen.factor_list(args.shift.to_s)
        when "--random" then random = Integer(args.shift)
        when "--seed" then seed = Integer(args.shift)
        when "--only" then only.merge!(gen.pins(args.shift.to_s))
        when "--batch" then batch = Integer(args.shift)
        when "--jobs" then jobs = Integer(args.shift)
        when "--out" then out = File.expand_path(args.shift || raise(ArgumentError))
        when "--timeout" then timeout = Integer(args.shift)
        when "--keep" then keep = true
        when "--no-reduce" then reduce = false
        when "--no-confirm" then confirm = false
        when "--modes"
          modes = args.shift.to_s.split(",", -1)
          raise ArgumentError, "--modes takes #{MODES.keys.join(", ")}" if modes.empty? || !modes.all? { |m| MODES.key?(m) }
        else raise ArgumentError
        end
      end
      raise ArgumentError unless (1..gen::FACTORS.size).cover?(strength) && (also.empty? || also.size >= 3) &&
                                 [batch, jobs, timeout].all?(&:positive?) && (random.nil? || random.positive?)
    rescue ArgumentError, TypeError => e
      warn "#{name}: #{e.message}" unless e.message == "ArgumentError"
      warn usage
      return 4
    end
    root = File.expand_path("..", __dir__)
    spinel = File.expand_path(ENV["SPINEL"] || File.join(root, "spinel"))
    unless File.executable?(spinel)
      warn "#{name}: no spinel at #{spinel} (build it, or set SPINEL)"
      return 4
    end
    if RUBY_VERSION < "4.0"
      warn "#{name}: ruby #{RUBY_VERSION} words its messages its own way; spinel follows 4.0"
    end
    # A directory the tool wrote holds its summary, or at least its lock (a
    # run stopped before the summary was begun); any other files are someone
    # else's.
    if File.directory?(out) && !Dir.empty?(out) && %w[summary.txt .lock].none? { |f| File.exist?(File.join(out, f)) }
      warn "#{name}: #{out} holds files the tool did not write; give --out an empty or new directory"
      return 4
    end
    FileUtils.mkdir_p(out)
    # one run at a time in a directory: another run's cleanup would take this
    # one's findings; held open to the end of the run: closing it, or letting
    # it be collected, releases the lock
    dir_lock = File.open(File.join(out, ".lock"), File::RDWR | File::CREAT)
    unless dir_lock.flock(File::LOCK_EX | File::LOCK_NB)
      warn "#{name}: another run is using #{out}; give --out another directory"
      return 4
    end

    work = nil
    tmpdir = ENV["TMPDIR"]
    probe = nil
    coverage = nil
    Thread.report_on_exception = false # a worker's failure is reported once, below
    begin
      if random
        # a generator that numbers its own cases (the share probe, by a
        # row's place in the draw) gives its random ones itself
        cases = if gen.respond_to?(:random_cases) then gen.random_cases(random, seed, only)
                else gen.pinned_cases(gen.random_rows(random, seed), only)
                end
        coverage = "#{random} random rows (seed #{seed})"
      else
        # a generator with its own covering (builtin_row_gen) takes no 3-way factors
        cases, want, got, want3, got3 = also.empty? ? gen.covering_cases(strength, seed, 100, only)
                                                    : gen.covering_cases(strength, seed, 100, only, also)
        coverage = "#{strength}-way covering array (seed #{seed}): the cases take #{got} of the #{want} " \
                   "#{strength}-way combinations of levels; #{want - got} were not taken"
        if want3
          coverage += "; and #{got3} of the #{want3} 3-way combinations of #{also.join(", ")}"
        end
      end
      coverage += "; pinned: #{only.map { |f, l| "#{f}=#{l}" }.join(" ")}" unless only.empty?
      (LABELS + %w[work summary.txt]).each { |p| FileUtils.rm_rf(File.join(out, p)) }
      File.write(File.join(out, "summary.txt"), "run in progress\n")
      work = keep ? File.join(out, "work") : Dir.mktmpdir(name.tr("_", "-"))
      FileUtils.mkdir_p(work)
      probe = Probe.new(gen, spinel, RbConfig.ruby, timeout, work, documented, undefined, keep, confirm, modes.uniq)
      # the C spinel keeps of a program that does not build, and the C
      # compiler's own temporary files, go to the work dir and with it
      ENV["TMPDIR"] = work
      queue = Queue.new
      # one mode to a program
      cases.group_by { |c| gen.flags([c]) }.each_value { |cs| cs.each_slice(batch) { |b| queue << b } }
      done = 0
      progress = Mutex.new
      started = Process.clock_gettime(Process::CLOCK_MONOTONIC)
      # every worker has ended before a failure is reported: the first one
      # stops the others (Probe#start)
      probe.finish(Array.new(jobs) do
        probe.start do
          while (b = (queue.pop(true) rescue nil))
            probe.check(b, probe.expected(b))
            progress.synchronize { done += b.size }
            $stderr.print "\r#{done}/#{cases.size} cases, #{probe.findings.size} findings"
          end
        end
      end)
      $stderr.puts
      ran = Process.clock_gettime(Process::CLOCK_MONOTONIC) - started
      probe.findings.sort_by! { |f| f.c.id }
      wrong = probe.findings.select { |f| probe.tier(f) == "wrong" }
      bad_ids = wrong.reject { |f| f.label == "interaction" }.to_h { |f| [f.c.id, true] }
      version = IO.popen([spinel, "--version"], err: File::NULL, &:read).strip
      report = "spinel: #{version}\nruby: #{RUBY_DESCRIPTION}\n#{coverage}\n" +
               (modes.empty? ? "" : "modes: plain, #{modes.uniq.join(", ")}\n") +
               probe.summary(cases, bad_ids)
      if reduce && !probe.findings.empty?
        $stderr.puts "reducing #{probe.findings.size} findings"
        probe.reduce(jobs)
      end
      took = Process.clock_gettime(Process::CLOCK_MONOTONIC) - started
      report += format("\nwall time: %ds to run the cases (jobs %d)", ran, jobs) +
                (reduce ? format(", %ds with the reduction\n", took) : "\n")
      report += "\n" + probe.groups(out)
      probe.write_findings(out)
      File.write(File.join(out, "summary.txt"), report)
      puts report
      puts "findings under #{out}"
      wrong.empty? ? 0 : 1
    rescue StandardError => e
      # the tool's own failure (CRuby did not run a generated program, a
      # generator bug) is no finding; what was found before it is still
      # written
      warn "#{name}: #{e.message}"
      if probe && !probe.findings.empty?
        probe.write_findings(out)
        File.write(File.join(out, "summary.txt"),
                   "run stopped: #{e.message}\nruby: #{RUBY_DESCRIPTION}\n#{coverage}\n\n#{probe.groups(out)}")
        warn "#{name}: the findings made before it are under #{out}"
      end
      4
    ensure
      ENV["TMPDIR"] = tmpdir if work
      FileUtils.rm_rf(work) if work && !keep
      dir_lock.close
    end
  end
end
