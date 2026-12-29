# measure.rb -- the measures of the goal, on whole programs.
#
# Usage: ruby tools/measure.rb --xpin BIN --programs FILE --out DIR
#                              [--fluxpinel BIN] [--ruby CMD] [--runs N]
#                              [--timeout SEC]
#
# The goal is one binary for a whole Ruby program
# (docs/guidelines/concept.md). The tool takes three measures of each
# program of FILE:
#
#   - the whole program runs: the binary gives the answer of CRuby
#   - the binary is fast and small: its time and its memory beside CRuby
#   - the build takes a practical time: the seconds of the build
#
# The tool reads the commands and the binaries only. It knows nothing of
# the way of the choice, so another way behind the same command gets the
# same measures.
#
# FILE has one program on each line, with tabs between the fields:
#
#   NAME  DIR  MAIN  ARGS  [SETUP]  [CLASSES]
#
# DIR is the directory of the program, from the directory of FILE. MAIN and
# ARGS are from DIR. SETUP is `PATH=COMMAND`: when PATH is not there, the
# output of COMMAND goes into it. CLASSES is the list of `--ext-class`, as
# A,B. A line with CLASSES and no SETUP has an empty SETUP field.
#
# The forms of a program:
#
#   cruby     CRuby runs MAIN
#   interp    the interpreter alone runs MAIN, with no build (--fluxpinel
#             BIN): the way of `spinel run`
#   select   the binary of `xpin compile --select MAIN`: the build sorts
#             the places of the interpreter from the native part
#   classes   the binary of `xpin compile --select --ext-class CLASSES`,
#             for a line with CLASSES: the author names the classes that
#             the interpreter calls
#   declared  the binary of `xpin build --executables`, for a DIR whose
#             spin.toml has a native_root: the author names the native part
#
# The output directory gets results.tsv and the binaries. Each line has the
# program, the form, the seconds of the build, the count of the places of
# the interpreter, the class of the answer (same, output, status, timeout,
# build, and noref when CRuby itself fails), the seconds of the best run
# and its memory in MB. The memory needs time(1) of GNU; with no such
# command the field is "-".

require "fileutils"
require "open3"
require "optparse"
require_relative "run_limited"

opts = { ruby: "ruby", runs: 3, timeout: 120 }
OptionParser.new do |o|
  o.on("--xpin BIN") { |v| opts[:xpin] = File.expand_path(v) }
  o.on("--fluxpinel BIN") { |v| opts[:fluxpinel] = File.expand_path(v) }
  o.on("--programs FILE") { |v| opts[:programs] = File.expand_path(v) }
  o.on("--out DIR") { |v| opts[:out] = File.expand_path(v) }
  o.on("--ruby CMD") { |v| opts[:ruby] = v }
  o.on("--runs N", Integer) { |v| opts[:runs] = v }
  o.on("--timeout SEC", Integer) { |v| opts[:timeout] = v }
end.parse!
%i[xpin programs out].each { |k| abort "measure: --#{k} is required" unless opts[k] }
abort "measure: --runs needs a number above 0" unless opts[:runs].positive?

OUT = opts[:out]
BIN = File.join(OUT, "bin")
FileUtils.rm_rf(OUT)
FileUtils.mkdir_p(BIN)

# the environment of each run: one time zone on each machine
ENV_OF_RUN = { "TZ" => "UTC" }.freeze
# the seconds that a build may take: the C compiler takes most of them
BUILD_LIMIT = 900
GNU_TIME = "/usr/bin/time"
HAS_GNU_TIME = File.executable?(GNU_TIME) && system(GNU_TIME, "-f", "%M", "true", out: File::NULL, err: File::NULL)

Program = Struct.new(:name, :dir, :main, :args, :setup, :classes)
Result = Struct.new(:name, :form, :build, :places, :klass, :seconds, :mb, :detail)

base = File.dirname(opts[:programs])
programs = File.readlines(opts[:programs], chomp: true).reject { |l| l.start_with?("#") || l.strip.empty? }.map do |l|
  name, dir, main, args, setup, classes = l.split("\t")
  abort "measure: a line of #{opts[:programs]} needs NAME, DIR and MAIN: #{l}" unless name && dir && main
  Program.new(name, File.expand_path(dir, base), main, args.to_s.split, setup.to_s.empty? ? nil : setup,
              classes.to_s.empty? ? nil : classes)
end
abort "measure: no program in #{opts[:programs]}" if programs.empty?

rev, status = Open3.capture2("git", "-C", __dir__, "rev-parse", "HEAD", err: File::NULL)
abort "measure: git tells no commit of #{__dir__}" unless status.success? && !rev.strip.empty?

def clock
  Process.clock_gettime(Process::CLOCK_MONOTONIC)
end

# [stdout, stderr, status, seconds, MB] of one run of a command.
def run_once(cmd, dir, limit)
  note = File.join(OUT, "time.txt")
  full = HAS_GNU_TIME ? [GNU_TIME, "-o", note, "-f", "%M", *cmd] : cmd
  t = clock
  out, err, st = RunLimited.capture3(ENV_OF_RUN, full, limit: limit, chdir: dir, binmode: true)
  seconds = clock - t
  kb = HAS_GNU_TIME && File.exist?(note) ? File.read(note).lines.last.to_i : 0
  [out.b, err.b, st, seconds, kb.positive? ? kb / 1024.0 : nil]
end

# The best of the runs of a command: the one with the least seconds.
def best_run(cmd, dir, opts)
  Array.new(opts[:runs]) { run_once(cmd, dir, opts[:timeout]) }.min_by { |r| r[3] }
end

# The class of an answer beside the answer of CRuby. A CRuby that fails
# (a gem that is not there) gives no answer: no run is the same as it.
def klass_of(run, want)
  return :timeout if run[2] == RunLimited::TIMED_OUT
  return :noref unless want[2].zero?
  return :status if run[2] != want[2]
  run[0] == want[0] ? :same : :output
end

# Makes the file of SETUP when it is not there.
def setup(prog)
  return unless prog.setup
  path, cmd = prog.setup.split("=", 2)
  full = File.join(prog.dir, path)
  return if File.exist?(full)
  ok = system(cmd, chdir: prog.dir, out: full)
  abort "measure: the setup of #{prog.name} fails: #{cmd}" unless ok
end

# The build of the form select: [binary or nil, seconds, places, detail].
# With classes, the build of the form classes.
def build_select(prog, opts, classes = nil)
  bin = File.join(BIN, "#{File.basename(prog.dir)}-#{File.basename(prog.main, '.rb')}#{'-classes' if classes}")
  list = classes ? ["--ext-class", classes] : []
  t = clock
  out, err, st = RunLimited.capture3(ENV_OF_RUN, [opts[:xpin], "compile", "--select", *list, prog.main, "-o", bin],
                                     limit: BUILD_LIMIT, chdir: prog.dir)
  seconds = clock - t
  last = (out + err).lines.last.to_s.strip
  return [nil, seconds, nil, last[0, 200]] unless st.zero? && File.executable?(bin)
  places = if (m = last.match(/ with the interpreter for (that place|those (\d+) places)/))
             m[2] ? m[2].to_i : 1
           elsif last.include?("no interpreter")
             0
           end
  [bin, seconds, places, places ? "" : last[0, 200]]
end

# The build of the form classes, or nil for a line with no CLASSES.
def build_classes(prog, opts)
  prog.classes && build_select(prog, opts, prog.classes)
end

# The build of the form declared, or nil for a DIR with no native_root.
def build_declared(prog, opts)
  toml = File.join(prog.dir, "spin.toml")
  return nil unless File.exist?(toml) && File.read(toml).match?(/^\s*native_root\s*=/)
  bin = File.join(prog.dir, "build", "xpin", "bin", File.basename(prog.main, ".rb"))
  FileUtils.rm_f(bin)
  t = clock
  out, err, st = RunLimited.capture3(ENV_OF_RUN, [opts[:xpin], "build", "--executables"], limit: BUILD_LIMIT,
                                     chdir: prog.dir)
  seconds = clock - t
  ok = st.zero? && File.executable?(bin)
  [ok ? bin : nil, seconds, nil, ok ? "" : (out + err).lines.last.to_s.strip[0, 200]]
end

builds = {}
results = []
programs.each do |prog|
  setup(prog)
  want = best_run([opts[:ruby], prog.main, *prog.args], prog.dir, opts)
  # a CRuby that fails gives no answer to compare with: its error shows
  results << Result.new(prog.name, :cruby, nil, nil, nil, want[3], want[4],
                        want[2].zero? ? "" : want[1].lines.first.to_s.strip[0, 200])
  if opts[:fluxpinel]
    run = best_run([opts[:fluxpinel], prog.main, *prog.args], prog.dir, opts)
    klass = klass_of(run, want)
    results << Result.new(prog.name, :interp, nil, nil, klass, run[3], run[4],
                          klass == :same ? "" : run[1].lines.first.to_s.strip[0, 200])
  end
  { select: :build_select, classes: :build_classes, declared: :build_declared }.each do |form, how|
    # two lines of one program share a build, and a list of classes is a
    # build of its own
    key = [prog.dir, prog.main, form, (prog.classes if form == :classes)]
    builds[key] = send(how, prog, opts) unless builds.key?(key)
    bin, seconds, places, detail = builds[key]
    next if bin.nil? && seconds.nil?
    if bin.nil?
      results << Result.new(prog.name, form, seconds, places, :build, nil, nil, detail)
      next
    end
    run = best_run([bin, *prog.args], prog.dir, opts)
    klass = klass_of(run, want)
    detail = run[1].lines.first.to_s.strip[0, 200] unless klass == :same
    results << Result.new(prog.name, form, seconds, places, klass, run[3], run[4], detail)
  end
end
FileUtils.rm_f(File.join(OUT, "time.txt"))

def cell(v, digits = nil)
  return "-" if v.nil?
  digits ? format("%.#{digits}f", v) : v.to_s
end

head = %w[program form build_s places answer run_s memory_mb detail]
rows = results.map do |r|
  [r.name, r.form, cell(r.build, 1), cell(r.places), cell(r.klass), cell(r.seconds, 2), cell(r.mb, 0), r.detail]
end
File.write(File.join(OUT, "results.tsv"), ([head] + rows).map { |row| row.join("\t") }.join("\n") + "\n")

puts "measure: spinel #{rev.strip[0, 12]}, #{Time.now.utc.strftime('%Y-%m-%d')}"
widths = head[0, 7].each_index.map { |i| ([head] + rows).map { |row| row[i].to_s.size }.max }
([head] + rows).each do |row|
  line = row[0, 7].each_with_index.map { |c, i| c.to_s.ljust(widths[i]) }.join("  ").rstrip
  puts row[7].to_s.empty? || row.equal?(head) ? line : "#{line}  (#{row[7]})"
end
