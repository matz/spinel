# select_agree.rb -- xpin compile --select on the programs that spinel
# refuses.
#
# Usage: ruby tools/select_agree.rb --spinel DIR --xpin BIN --out DIR
#                                   --list FILE
#                                   [--ruby CMD] [--jobs N] [--timeout SEC]
#
# The programs are those of test/reject of spinel, as in tools/reject.rb.
# Each one has a place that spinel refuses, so the programs are the
# material for the rules of the choice (lib/fluxpinel/xpin/select): a rule
# that is new moves programs from the interpreter to native code.
#
# The tool reads the command and the binary only. It knows nothing of the
# way of the choice, so another way behind the same command gets the same
# counts.
#
# The steps:
#
#   1. `xpin compile --select --dry-run` tells the form of the binary of
#      each program. It makes no binary, so this step takes seconds.
#   2. The tool builds each program that spinel compiles with the
#      interpreter for some places. CRuby gives the answer of the program,
#      as in tools/reject.rb. The other programs get no build: the
#      interpreter runs all of such a program, and tools/reject.rb checks
#      that.
#
# The forms of a binary:
#
#   native  spinel compiles the program, and the interpreter runs the
#           places that spinel refuses
#   all     the interpreter runs all of the program: the choice has no
#           rule for a place, or leaves it
#   alone   spinel compiles the program with no interpreter: with its own
#           Integer, or with the Integer of the interpreter (the detail
#           then has the option of spinel)
#   failed  the command fails
#
# The output directory gets:
#
#   results.tsv  the name, the form, the count of the places of the
#                interpreter, the class of the answer (same, output,
#                status, timeout, build), the seconds of the build, and
#                one line of detail
#   reasons.tsv  each reason for the form `all`, with the count of its
#                programs: the places that a new rule can take
#   bin/         the binaries
#
# --list FILE gets the names of the programs of the form `native` that
# give the CRuby answer, each with the count of its places.

require "etc"
require "fileutils"
require "open3"
require "optparse"
require_relative "run_limited"

opts = { jobs: Etc.nprocessors, timeout: 10, ruby: "ruby" }
OptionParser.new do |o|
  o.on("--spinel DIR") { |v| opts[:spinel] = File.expand_path(v) }
  o.on("--xpin BIN") { |v| opts[:xpin] = File.expand_path(v) }
  o.on("--out DIR") { |v| opts[:out] = File.expand_path(v) }
  o.on("--list FILE") { |v| opts[:list] = File.expand_path(v) }
  o.on("--ruby CMD") { |v| opts[:ruby] = v }
  o.on("--jobs N", Integer) { |v| opts[:jobs] = v }
  o.on("--timeout SEC", Integer) { |v| opts[:timeout] = v }
end.parse!
%i[spinel xpin out list].each { |k| abort "select_agree: --#{k} is required" unless opts[k] }
abort "select_agree: --jobs needs a number above 0" unless opts[:jobs].positive?

SPINEL_DIR = opts[:spinel]
DIR = "test/reject"
OUT = opts[:out]
BIN = File.join(OUT, "bin")
FileUtils.rm_rf(OUT)
FileUtils.mkdir_p(BIN)

UNSTABLE = File.readlines(File.join(__dir__, "reject_unstable.tsv"), chomp: true)
               .reject { |l| l.start_with?("#") || l.strip.empty? }
               .map { |l| l.split("\t").first }

names = Dir.glob("*.rb", base: File.join(SPINEL_DIR, DIR)).map { |f| f.delete_suffix(".rb") }.sort - UNSTABLE
abort "select_agree: no program to run in #{File.join(SPINEL_DIR, DIR)}" if names.empty?

# The commit of spinel, for the head of the list. The tool asks for it
# before the builds: a list with no commit does not tell what it counts.
rev, status = Open3.capture2("git", "-C", SPINEL_DIR, "rev-parse", "HEAD", err: File::NULL)
abort "select_agree: git tells no commit of #{SPINEL_DIR}" unless status.success? && !rev.strip.empty?
REV = rev.strip

# the environment of each run: one time zone on each machine
ENV_OF_RUN = { "TZ" => "UTC" }.freeze
# the seconds that a build may take: the C compiler takes most of them
BUILD_LIMIT = 600

Result = Struct.new(:name, :form, :places, :klass, :seconds, :detail)

# Runs the block on each item, in threads. It answers the results in the
# order of the items.
def each_in_threads(items, jobs)
  queue = Queue.new
  items.each_with_index { |item, i| queue << [item, i] }
  queue.close
  Array.new(jobs) do
    Thread.new do
      list = []
      while (pair = queue.pop)
        list << [pair[1], yield(pair[0])]
      end
      list
    end
  end.flat_map(&:value).sort_by(&:first).map(&:last)
end

def xpin(opts, *args, limit:)
  RunLimited.capture3(ENV_OF_RUN, [opts[:xpin], "compile", "--select", *args], limit: limit, chdir: SPINEL_DIR)
end

# The form of the binary of a program, from the last line of --dry-run.
def form_of(name, opts)
  out, err, st = xpin(opts, "--dry-run", "#{DIR}/#{name}.rb", limit: BUILD_LIMIT)
  last = out.lines.last.to_s.chomp
  if st != 0
    Result.new(name, :failed, 0, nil, nil, (err.lines.last || "the command exits with #{st}").strip[0, 200])
  elsif (m = last.match(/ and the binary has the interpreter for (that place|those (\d+) places)\z/))
    Result.new(name, :native, m[2] ? m[2].to_i : 1, nil, nil, "")
  elsif (m = last.match(/: the interpreter runs all of the program: (.*)\z/))
    Result.new(name, :all, 0, nil, nil, m[1])
  elsif (m = last.match(/: spinel compiles \S+( with --int-overflow \S+)?, and the binary has no interpreter\z/))
    Result.new(name, :alone, 0, nil, nil, m[1].to_s.strip)
  else
    Result.new(name, :failed, 0, nil, nil, "the tool does not read the line: #{last[0, 160]}")
  end
end

# [stdout, the first line of stderr, status] of a command, in the spinel
# tree. The status is 124 on a timeout.
def answer(cmd, limit)
  out, err, st = RunLimited.capture3(ENV_OF_RUN, cmd, limit: limit, chdir: SPINEL_DIR, binmode: true)
  [out.b, err.b.lines.first.to_s.strip, st]
end

# The build of a program of the form `native`, and its answer against the
# answer of CRuby.
def check(result, opts)
  name = result.name
  binary = File.join(BIN, name)
  start = Process.clock_gettime(Process::CLOCK_MONOTONIC)
  _, err, st = xpin(opts, "#{DIR}/#{name}.rb", "-o", binary, limit: BUILD_LIMIT)
  result.seconds = Process.clock_gettime(Process::CLOCK_MONOTONIC) - start
  unless st == 0 && File.executable?(binary)
    result.klass = :build
    result.detail = (err.lines.last || "the command exits with #{st}").strip[0, 200]
    return result
  end
  want = answer([opts[:ruby], "--enable-frozen-string-literal", "#{DIR}/#{name}.rb"], opts[:timeout])
  got = answer([binary], opts[:timeout])
  result.klass = if want[2] == RunLimited::TIMED_OUT || got[2] == RunLimited::TIMED_OUT then :timeout
                 elsif want[0] != got[0] then :output
                 elsif want[2] != got[2] then :status
                 else :same
                 end
  result.detail = "CRuby exits with #{want[2]}, the binary with #{got[2]}"
  result.detail += ": #{got[1][0, 200]}" unless got[1].empty? || result.klass == :same
  result
end

results = each_in_threads(names, opts[:jobs]) { |name| form_of(name, opts) }
by_form = results.group_by(&:form)
native = by_form[:native] || []
each_in_threads(native, opts[:jobs]) { |result| check(result, opts) }

rows = results.map do |r|
  seconds = r.seconds ? format("%.1f", r.seconds) : ""
  "#{r.name}\t#{r.form}\t#{r.places}\t#{r.klass}\t#{seconds}\t#{r.detail}\n"
end
File.write(File.join(OUT, "results.tsv"), rows.join)

# a reason with no name of a file: the programs of one kind are one line
reasons = (by_form[:all] || []).map { |r| r.detail.gsub(%r{\S+\.rb:\d+}, "FILE:LINE") }.tally.sort_by { |why, n| [-n, why] }
File.write(File.join(OUT, "reasons.tsv"), reasons.map { |why, n| "#{n}\t#{why}\n" }.join)

forms = %i[native all alone failed].map { |f| "#{f} #{(by_form[f] || []).size}" }.join(", ")
puts "select_agree: #{results.size} programs of #{DIR}: #{forms}"
by_class = native.group_by(&:klass)
classes = %i[same output status timeout build].map { |k| "#{k} #{(by_class[k] || []).size}" }.join(", ")
puts "select_agree: the #{native.size} programs of the form native: #{classes}"
times = native.filter_map(&:seconds).sort
unless times.empty?
  puts format("select_agree: the build of a program: median %.1f s, longest %.1f s", times[times.size / 2], times.last)
end
native.reject { |r| r.klass == :same }.each { |r| puts "select_agree: #{r.name}: #{r.klass}: #{r.detail}" }
(by_form[:failed] || []).each { |r| puts "select_agree: #{r.name}: failed: #{r.detail}" }
puts "select_agree: the reasons for the form all, with the most programs:"
reasons.first(10).each { |why, n| puts format("  %4d  %s", n, why[0, 150]) }

same = by_class[:same] || []
head = "# The programs of #{DIR} of spinel that xpin compile --select builds with the\n" \
       "# interpreter for some places, and that answer as CRuby does. Each line has\n" \
       "# the name and the count of the places. make select-agree writes this file.\n" \
       "# spinel: #{REV[0, 12]}\n"
File.write(opts[:list], head + same.map { |r| "#{r.name}\t#{r.places}\n" }.join)
puts "select_agree: wrote #{same.size} names to #{opts[:list]}"
