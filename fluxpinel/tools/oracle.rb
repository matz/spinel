# oracle.rb -- run the spinel test corpus under CRuby, Fluxpinel and AOT.
#
# Usage: ruby tools/oracle.rb --spinel DIR --fluxpinel BIN --out DIR
#                             [--int-overflow promote|raise] [--jobs N] [FILE...]
#
# Both sides run in one integer overflow mode (default promote). Fluxpinel must
# be built in that mode. Raise mode leaves out promote_*.rb. Promote mode
# runs every test: spinel itself runs the tests with no promote_ in the
# name in raise mode only, and tools/oracle_known.tsv lists the ones whose
# .expected holds only in raise mode.
#
# CRuby's answer is the .expected file of each test (spinel snapshots it from
# CRuby). Fluxpinel and AOT run with TZ=UTC. Fluxpinel runs first. When Fluxpinel runs the program, spinel compiles it and
# the AOT binary runs too. The three stdouts then classify the test:
#
#   agree          Fluxpinel and AOT both give the CRuby answer
#   aot_differs    Fluxpinel gives the CRuby answer, AOT does not: a suspect in
#                  the analysis or the codegen of spinel
#   fx_only      Fluxpinel gives the CRuby answer, spinel refuses the program
#   shared_differs Fluxpinel and AOT give the same wrong answer: a suspect in the
#                  shared runtime, or a deviation that spinel accepts
#   fx_differs   AOT gives the CRuby answer (or spinel refuses), Fluxpinel does not
#   all_differ     all three answers differ
#
# Tests that Fluxpinel cannot run are counted by reason:
#
#   fx_unsupported  a gap of Fluxpinel (an uncaught NotImplementedError)
#   fx_missing      a builtin method is missing (FX_TRACE_MISSING)
#   fx_crash        a signal or a timeout (--timeout SEC, 10 by default)
#
# A test whose compile by spinel runs out of time is counted as aot_timeout.
#
# tools/oracle_known.tsv lists the known differences. A listed test that
# still differs is counted as known, not in its class above. A listed test
# that agrees is counted as known_fixed: its line can go.
#
# The run fails when a test is in aot_differs, fx_only, shared_differs or
# all_differ: each one is a suspect in spinel that the list does not name.
#
# tools/oracle_unstable.tsv lists the tests whose answer under Fluxpinel is
# not stable (a count of collections, for one). The oracle does not run them.
#
# The output directory gets results.tsv, report.md and, for each test of an
# interesting class, the outputs under cases/.
#
# --agree FILE runs the whole corpus under Fluxpinel only and writes to FILE
# the names of the tests that give the CRuby answer. The answer of AOT has
# no part in the list, so spinel compiles nothing and the run takes about a
# minute.
# --regress FILE runs only the tests that FILE names, under Fluxpinel only,
# and fails when one of them no longer gives the CRuby answer. A change of
# spinel can break Fluxpinel, and this run finds it in seconds.

require "etc"
require "fileutils"
require "optparse"
require "rbconfig"
require_relative "run_limited"

opts = { jobs: Etc.nprocessors, timeout: 10, compile_timeout: 300, mode: "promote" }
OptionParser.new do |o|
  o.on("--spinel DIR") { |v| opts[:spinel] = File.expand_path(v) }
  o.on("--int-overflow MODE", %w[promote raise]) { |v| opts[:mode] = v }
  o.on("--fluxpinel BIN") { |v| opts[:fluxpinel] = File.expand_path(v) }
  o.on("--out DIR") { |v| opts[:out] = File.expand_path(v) }
  o.on("--jobs N", Integer) { |v| opts[:jobs] = v }
  o.on("--timeout SEC", Integer) { |v| opts[:timeout] = v }
  o.on("--agree FILE") { |v| opts[:agree] = File.expand_path(v) }
  o.on("--regress FILE") { |v| opts[:regress] = File.expand_path(v) }
end.parse!
%i[spinel fluxpinel out].each { |k| abort "oracle: --#{k} is required" unless opts[k] }
abort "oracle: --agree and --regress do not go together" if opts[:agree] && opts[:regress]
abort "oracle: --agree runs the whole corpus, with no FILE" if opts[:agree] && !ARGV.empty?

SPINEL_DIR = opts[:spinel]
FLUXPINEL = opts[:fluxpinel]
OUT = opts[:out]
FileUtils.rm_rf(OUT)
FileUtils.mkdir_p(File.join(OUT, "bin"))
FileUtils.mkdir_p(File.join(OUT, "cases"))

# ---- which spinel ----

spinel_rev = `git -C #{SPINEL_DIR} rev-parse HEAD`.strip
dirty = `git -C #{SPINEL_DIR} status --porcelain --untracked-files=no`.lines.size
rev_file = File.join(File.dirname(FLUXPINEL), "spinel.rev")
fx_rev = File.exist?(rev_file) ? File.read(rev_file).strip : "(unknown)"
rev_note = fx_rev == spinel_rev ? "same commit" : "DIFFERENT commit: rebuild Fluxpinel"
warn "oracle: Fluxpinel was built from #{fx_rev[0, 12]}, the spinel tree is #{spinel_rev[0, 12]}" if fx_rev != spinel_rev
mode_file = File.join(File.dirname(FLUXPINEL), "int_overflow")
fx_mode = File.exist?(mode_file) ? File.read(mode_file).strip.downcase : "(unknown)"
abort "oracle: Fluxpinel is built in #{fx_mode} mode, the oracle runs in #{opts[:mode]}" if fx_mode != opts[:mode]
OVERFLOW_FLAG = "--int-overflow=#{opts[:mode]}"

# ---- the corpus ----

tests = ARGV.empty? ? Dir.glob(File.join(SPINEL_DIR, "test", "*.rb")).sort : ARGV.map { |f| File.expand_path(f) }
if opts[:regress]
  names = File.readlines(opts[:regress], chomp: true).reject { |l| l.start_with?("#") || l.empty? }
  tests = names.map { |n| File.join(SPINEL_DIR, "test", "#{n}.rb") }
  gone = tests.reject { |t| File.exist?(t) }
  warn "oracle: #{gone.size} listed tests are no longer in the corpus" unless gone.empty?
  tests -= gone
end
tests.reject! { |t| File.basename(t).start_with?("promote_") } if opts[:mode] == "raise"
tests.select! { |t| File.exist?("#{t}.expected") }

# The tests whose answer under Fluxpinel is not stable are out of the corpus,
# and so out of the agree list that a run writes.
UNSTABLE = File.readlines(File.join(__dir__, "oracle_unstable.tsv"), chomp: true)
               .reject { |l| l.start_with?("#") || l.strip.empty? }
               .map { |l| l.split("\t").first }
tests.reject! { |t| UNSTABLE.include?(File.basename(t, ".rb")) }

KNOWN = File.readlines(File.join(__dir__, "oracle_known.tsv"), chomp: true)
            .reject { |l| l.start_with?("#") || l.strip.empty? }
            .to_h { |l| name, what, link = l.split("\t"); [name, "#{what} (#{link})"] }

def norm(s) = s.b.gsub(/\r$/, "")

# Each run has TZ=UTC, as tools/reject.rb sets it: the time zone of the
# machine does not change an answer. A wrong offset of a Time can equal the
# offset of the machine, and the test then agrees on that machine only.
ENV_OF_RUN = { "TZ" => "UTC" }.freeze

# Runs cmd in the spinel tree, as spinel's own test run does. Answers
# [stdout, stderr, status]; status is 124 on a timeout, 128 + n on signal n.
def run(cmd, timeout:, stdin: nil, env: {})
  out, err, st = RunLimited.capture3(ENV_OF_RUN.merge(env), cmd, limit: timeout, chdir: SPINEL_DIR,
                                     stdin_data: stdin || "", binmode: true)
  [norm(out), err, st]
end

def first_diff(want, got)
  w, g = want.lines, got.lines
  i = (0...[w.size, g.size].max).find { |k| w[k] != g[k] } || 0
  "line #{i + 1}: want #{w[i].inspect}, got #{g[i].inspect}"
end

Result = Struct.new(:test, :klass, :detail)

# The calls a hand-written method answered while a row of the generated
# table fits them (FX_TRACE_SHADOW, src/builtin.c): "io/io#winsize/0" to
# the tests that made the call. tools/builtin_census.rb reads the file.
SHADOWED = Hash.new { |h, k| h[k] = [] }
SHADOW_LOCK = Mutex.new
def note_shadowed(name, lerr)
  found = lerr.scan(/^fluxpinel: shadowed builtin (\S+)$/).flatten.uniq
  return if found.empty?
  SHADOW_LOCK.synchronize { found.each { |m| SHADOWED[m] << name } }
end

def write_shadowed(file)
  lines = SHADOWED.sort.map { |m, tests| "#{m}\t#{tests.size}\t#{tests.sort.first(3).join(' ')}" }
  File.write(file, lines.join("\n") + (lines.empty? ? "" : "\n"))
  lines.size
end

def check(test, opts)
  name = File.basename(test, ".rb")
  rel = File.join("test", File.basename(test))
  return Result.new(name, :skipped, "has .args") if File.exist?("#{test}.args")
  # the .expected of a `# spinel: not-cruby` test is the answer of spinel, not of CRuby
  if File.foreach(test).first(5).any? { |l| l.start_with?("# spinel: not-cruby") }
    return Result.new(name, :skipped, "not-cruby")
  end
  # a test that spinel has not snapshot yet (work in progress in its tree)
  return Result.new(name, :skipped, "no .expected") unless File.exist?("#{test}.expected")
  stdin =File.exist?("#{test}.stdin") ? File.binread("#{test}.stdin") : nil
  want = norm(File.binread("#{test}.expected"))

  lout, lerr, lst = run([FLUXPINEL, rel], timeout: opts[:timeout], stdin: stdin,
                        env: { "FX_TRACE_MISSING" => "1", "FX_TRACE_SHADOW" => "1" })
  note_shadowed(name, lerr)
  if lst == 1 && lerr =~ /fluxpinel: unsupported (.*) \(NotImplementedError\)$/
    return Result.new(name, :fx_unsupported, $1)
  end
  return Result.new(name, :fx_crash, lst == 124 ? "timeout" : "status #{lst}") if lst >= 124
  fx_ok = lout == want
  if !fx_ok && lerr =~ /^fluxpinel: missing builtin (\S+)$/
    return Result.new(name, :fx_missing, $1)
  end
  if opts[:agree]
    return Result.new(name, fx_ok ? :agree : :fx_differs, fx_ok ? "" : first_diff(want, lout))
  end
  if opts[:regress]
    return Result.new(name, :agree, "") if fx_ok
    dir = File.join(OUT, "cases", name)
    FileUtils.mkdir_p(dir)
    File.binwrite(File.join(dir, "expected"), want)
    File.binwrite(File.join(dir, "fluxpinel.out"), lout)
    File.write(File.join(dir, "fluxpinel.err"), lerr)
    return Result.new(name, :fx_differs, first_diff(want, lout))
  end

  bin = File.join(OUT, "bin", name)
  _, cerr, cst = run([File.join(SPINEL_DIR, "spinel"), rel, OVERFLOW_FLAG, "-o", bin], timeout: opts[:compile_timeout])
  # a compile that ran out of time tells nothing: on a loaded machine, a
  # large test passes the limit
  return Result.new(name, :aot_timeout, "the compile took more than #{opts[:compile_timeout]} seconds") if cst == 124
  if cst != 0
    aout = nil
    refusal = cerr.lines.grep(/\S/).last.to_s.strip[0, 160]
  else
    aout, = run([bin], timeout: opts[:timeout], stdin: stdin)
    FileUtils.rm_f(bin)
  end
  aot_ok = aout == want

  klass, detail =
    if fx_ok && aot_ok then [:agree, ""]
    elsif fx_ok && aout.nil? then [:fx_only, refusal]
    elsif fx_ok then [:aot_differs, first_diff(want, aout)]
    elsif aout && aout == lout then [:shared_differs, first_diff(want, lout)]
    elsif aot_ok || aout.nil? then [:fx_differs, first_diff(want, lout)]
    else [:all_differ, first_diff(want, lout)]
    end
  unless %i[agree].include?(klass)
    dir = File.join(OUT, "cases", name)
    FileUtils.mkdir_p(dir)
    File.binwrite(File.join(dir, "expected"), want)
    File.binwrite(File.join(dir, "fluxpinel.out"), lout)
    File.write(File.join(dir, "fluxpinel.err"), lerr)
    File.binwrite(File.join(dir, "aot.out"), aout) if aout
    File.write(File.join(dir, "spinel.err"), cerr) if cst != 0
  end
  Result.new(name, klass, detail)
end

# ---- run ----

# A test writes its scratch files in the spinel tree and deletes them at its
# end. A run that stops early leaves them there, so the oracle removes the
# untracked files that the run adds.
def untracked = `git -C #{SPINEL_DIR} ls-files -z --others --exclude-standard`.split("\0")
untracked_before = untracked

queue = Queue.new
tests.each { |t| queue << t }
results = []
lock = Mutex.new
done = 0
workers = Array.new(opts[:jobs]) do
  Thread.new do
    while (t = (queue.pop(true) rescue nil))
      r = check(t, opts)
      if KNOWN.key?(r.test)
        r = Result.new(r.test, r.klass == :agree ? :known_fixed : :known, KNOWN[r.test])
      end
      lock.synchronize do
        results << r
        done += 1
        $stderr.print "\roracle: #{done}/#{tests.size}" if $stderr.tty? && (done % 50 == 0 || done == tests.size)
      end
    end
  end
end
workers.each(&:join)
$stderr.puts
left = untracked - untracked_before
left.each { |f| FileUtils.rm_f(File.join(SPINEL_DIR, f)) }
warn "oracle: removed #{left.size} files that the tests left in the spinel tree" unless left.empty?
results.sort_by!(&:test)

# ---- regress ----

shadowed_file = File.join(OUT, "shadowed.txt")
nshadowed = write_shadowed(shadowed_file)

if opts[:regress]
  bad = results.reject { |r| %i[agree known_fixed].include?(r.klass) }
  # The first question on a failed test: did the test change, or did the
  # code under it? The list names the commit of spinel it was written at,
  # and git tells the test files that changed since. A checkout with no
  # history (a shallow clone) gives no answer, and the run prints none.
  list_rev = File.foreach(opts[:regress]).first(5).join[/spinel: (\h+)/, 1]
  changed = nil
  if list_rev && !bad.empty? && system("git", "-C", SPINEL_DIR, "cat-file", "-e", "#{list_rev}^{commit}", err: File::NULL)
    names = `git -C #{SPINEL_DIR} diff --name-only #{list_rev} -- test/`.lines(chomp: true)
    changed = names.map { |f| File.basename(f).sub(/\.rb(\..*)?\z/, "") }.uniq
  end
  bad.each do |r|
    puts "regress: #{r.test}: #{r.klass} #{r.detail}"
    next unless changed
    if changed.include?(r.test)
      puts "regress:   the test changed in spinel since the list was written (#{list_rev})"
    else
      puts "regress:   the test is as it was at #{list_rev}: the runtime of spinel or Fluxpinel changed"
    end
  end
  puts "regress: #{results.size - bad.size} of #{results.size} tests give the CRuby answer"
  unless bad.empty?
    puts "regress: to go on, fix Fluxpinel, or run make agree to take the tests off the list " \
         "and give the reason in the commit message"
  end
  puts "regress: the outputs are under #{File.join(OUT, 'cases')}" unless bad.empty?
  # A method that went missing: the state of its wrappers tells why.
  missing = bad.select { |r| r.klass == :fx_missing }.map(&:detail).uniq
  unless missing.empty?
    puts "regress: the missing methods (tools/bop_why.rb):"
    system(RbConfig.ruby, File.join(__dir__, "bop_why.rb"), File.dirname(FLUXPINEL), *missing)
  end
  puts "regress: #{nshadowed} hand-written methods shadow a generated wrapper (#{shadowed_file})"
  exit(bad.empty? ? 0 : 1)
end

# ---- agree ----

if opts[:agree]
  agree = results.select { |r| %i[agree known_fixed].include?(r.klass) }.map(&:test)
  old = File.exist?(opts[:agree]) ? File.readlines(opts[:agree], chomp: true) : []
  old.reject! { |l| l.start_with?("#") || l.empty? }
  head = "# The spinel tests that Fluxpinel answers right, for make regress.\n" \
         "# make agree writes this file. spinel: #{spinel_rev[0, 12]}\n"
  File.write(opts[:agree], head + agree.map { |t| "#{t}\n" }.join)
  gained, lost = agree - old, old - agree
  lost.each { |t| puts "agree: lost #{t}" }
  puts "agree: #{agree.size} of #{results.size} tests give the CRuby answer " \
       "(#{gained.size} gained, #{lost.size} lost)"
  puts "agree: the list is #{opts[:agree]}"
  exit 0
end

# ---- report ----

File.write(File.join(OUT, "results.tsv"), results.map { |r| [r.test, r.klass, r.detail].join("\t") }.join("\n") + "\n")

ORDER = %i[agree aot_differs fx_only shared_differs fx_differs all_differ known known_fixed
           fx_unsupported fx_missing fx_crash aot_timeout skipped].freeze
SUSPECTS = %i[aot_differs fx_only shared_differs all_differ].freeze
by = results.group_by(&:klass)
ran = results.count do |r|
  %i[agree aot_differs fx_only shared_differs fx_differs all_differ known known_fixed].include?(r.klass)
end

md = +"# Oracle report\n\n"
md << "- spinel: `#{spinel_rev[0, 12]}`#{dirty > 0 ? " (#{dirty} modified files)" : ""}\n"
md << "- Fluxpinel built from: `#{fx_rev[0, 12]}` (#{rev_note})\n"
md << "- integer overflow: #{opts[:mode]} (Fluxpinel and AOT)\n"
md << "- tests: #{results.size} (Fluxpinel runs #{ran}, #{(100.0 * ran / results.size).round(1)}%)\n\n"
md << "| class | tests |\n|---|---|\n"
ORDER.each { |k| md << "| #{k} | #{(by[k] || []).size} |\n" }

top = lambda do |klass, title|
  rs = by[klass] || []
  return if rs.empty?
  md << "\n## #{title}\n\n| count | #{klass == :fx_missing ? 'method' : 'reason'} |\n|---|---|\n"
  rs.group_by(&:detail).sort_by { |d, v| [-v.size, d] }.first(40).each { |d, v| md << "| #{v.size} | `#{d}` |\n" }
end
top.(:fx_unsupported, "Unsupported in the walker (top 40)")
top.(:fx_missing, "Missing builtin methods (top 40)")
unless SHADOWED.empty?
  md << "\n## Hand-written methods that shadow a generated wrapper (#{SHADOWED.size})\n\n| method | tests |\n|---|---|\n"
  SHADOWED.sort.each { |m, tests| md << "| `#{m}` | #{tests.size} |\n" }
end

%i[aot_differs fx_only shared_differs fx_differs all_differ known known_fixed fx_crash aot_timeout].each do |k|
  rs = by[k] || []
  next if rs.empty?
  md << "\n## #{k} (#{rs.size})\n\n"
  rs.each { |r| md << "- `#{r.test}`: #{r.detail}\n" }
end
File.write(File.join(OUT, "report.md"), md)
puts md.lines.take_while { |l| !l.start_with?("\n## ") && !l.start_with?("## ") }.join
puts "\nfull report: #{File.join(OUT, 'report.md')}"

suspects = results.select { |r| SUSPECTS.include?(r.klass) }
suspects.each { |r| puts "oracle: #{r.test}: #{r.klass} #{r.detail}" }
unless suspects.empty?
  puts "oracle: #{suspects.size} tests differ and tools/oracle_known.tsv does not list them"
  exit 1
end
