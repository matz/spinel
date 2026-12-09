# reject.rb -- run the programs that spinel refuses under CRuby and
# Fluxpinel.
#
# Usage: ruby tools/reject.rb --spinel DIR --fluxpinel BIN --out DIR
#                             (--agree FILE | --regress FILE)
#                             [--ruby CMD] [--jobs N] [--timeout SEC]
#
# The programs are those of test/reject of spinel: spinel refuses each one
# at compile time, and its own check keeps that so (tools/refusals.sh of
# spinel). They are the programs that the interpreter runs in place of
# spinel, so the list of the programs that Fluxpinel answers right is the
# list of the refusals that the interpreter covers.
#
# The answer of a program is its stdout and its exit status. The answer of
# CRuby comes from a run of CRuby here: test/reject has no .expected file
# for most programs. CRuby runs with --enable-frozen-string-literal, as a
# String literal is frozen in spinel and in Fluxpinel. The two run with
# TZ=UTC, so the time zone of the machine does not change an answer.
#
# tools/reject_unstable.tsv lists the programs whose answer is not stable
# (a random choice, for one). The tool does not run them.
#
# --agree FILE runs each program and writes to FILE the names of the
# programs that give the CRuby answer.
# --regress FILE runs only the programs that FILE names, and fails when
# one of them no longer gives the CRuby answer.
#
# The output directory gets results.tsv: the name, the class (same,
# output, status, timeout) and one line of detail for each program.

require "etc"
require "fileutils"
require "optparse"
require_relative "run_limited"

opts = { jobs: Etc.nprocessors, timeout: 10, ruby: "ruby" }
OptionParser.new do |o|
  o.on("--spinel DIR") { |v| opts[:spinel] = File.expand_path(v) }
  o.on("--fluxpinel BIN") { |v| opts[:fluxpinel] = File.expand_path(v) }
  o.on("--out DIR") { |v| opts[:out] = File.expand_path(v) }
  o.on("--ruby CMD") { |v| opts[:ruby] = v }
  o.on("--jobs N", Integer) { |v| opts[:jobs] = v }
  o.on("--timeout SEC", Integer) { |v| opts[:timeout] = v }
  o.on("--agree FILE") { |v| opts[:agree] = File.expand_path(v) }
  o.on("--regress FILE") { |v| opts[:regress] = File.expand_path(v) }
end.parse!
%i[spinel fluxpinel out].each { |k| abort "reject: --#{k} is required" unless opts[k] }
abort "reject: give --agree FILE or --regress FILE" unless opts[:agree].nil? ^ opts[:regress].nil?
# with no job, no program runs: the check passes on nothing, and the list
# is empty
abort "reject: --jobs needs a number above 0" unless opts[:jobs].positive?

SPINEL_DIR = opts[:spinel]
DIR = "test/reject"
OUT = opts[:out]
FileUtils.rm_rf(OUT)
FileUtils.mkdir_p(OUT)

UNSTABLE = File.readlines(File.join(__dir__, "reject_unstable.tsv"), chomp: true)
               .reject { |l| l.start_with?("#") || l.strip.empty? }
               .map { |l| l.split("\t").first }

names = Dir.glob("*.rb", base: File.join(SPINEL_DIR, DIR)).map { |f| f.delete_suffix(".rb") }.sort
if opts[:regress]
  listed = File.readlines(opts[:regress], chomp: true).reject { |l| l.start_with?("#") || l.empty? }
  gone = listed - names
  warn "reject: #{gone.size} listed programs are no longer in #{DIR}" unless gone.empty?
  names = listed - gone
end
names -= UNSTABLE
# A listed program that spinel moved away is a warning, as spinel moves
# its tests. No program at all is a wrong --spinel or an empty list: the
# check must not pass on nothing.
abort "reject: no program to run in #{File.join(SPINEL_DIR, DIR)}" if names.empty?

# the environment of each run: one time zone on each machine
ENV_OF_RUN = { "TZ" => "UTC" }.freeze

# [stdout, the first line of stderr, status] of a command on a program, in
# the spinel tree. The status is 124 on a timeout.
def answer(cmd, name, limit)
  out, err, st = RunLimited.capture3(ENV_OF_RUN, [*cmd, "#{DIR}/#{name}.rb"], limit: limit, chdir: SPINEL_DIR, binmode: true)
  [out.b, err.b.lines.first.to_s.strip, st]
end

Result = Struct.new(:name, :klass, :detail)

def check(name, opts)
  want = answer([opts[:ruby], "--enable-frozen-string-literal"], name, opts[:timeout])
  got = answer([opts[:fluxpinel]], name, opts[:timeout])
  klass = if want[2] == RunLimited::TIMED_OUT || got[2] == RunLimited::TIMED_OUT then :timeout
          elsif want[0] != got[0] then :output
          elsif want[2] != got[2] then :status
          else :same
          end
  detail = "CRuby exits with #{want[2]}, Fluxpinel with #{got[2]}"
  detail += ": #{got[1][0, 200]}" unless got[1].empty? || klass == :same
  Result.new(name, klass, detail)
end

queue = Queue.new
names.each { |n| queue << n }
queue.close
results = Array.new(opts[:jobs]) do
  Thread.new do
    list = []
    while (name = queue.pop)
      list << check(name, opts)
    end
    list
  end
end.flat_map(&:value).sort_by(&:name)

File.write(File.join(OUT, "results.tsv"), results.map { |r| "#{r.name}\t#{r.klass}\t#{r.detail}\n" }.join)
by = results.group_by(&:klass)
counts = %i[same output status timeout].map { |k| "#{k} #{(by[k] || []).size}" }.join(", ")
puts "reject: #{results.size} programs of #{DIR}: #{counts}"

if opts[:agree]
  rev = `git -C #{SPINEL_DIR} rev-parse HEAD`.strip
  head = "# The programs of #{DIR} of spinel that Fluxpinel answers as CRuby does, for\n" \
         "# make regress. make agree writes this file. spinel: #{rev[0, 12]}\n"
  File.write(opts[:agree], head + (by[:same] || []).map { |r| "#{r.name}\n" }.join)
  puts "reject: wrote #{(by[:same] || []).size} names to #{opts[:agree]}"
else
  bad = results.reject { |r| r.klass == :same }
  bad.each { |r| puts "reject: #{r.name}: #{r.klass}: #{r.detail}" }
  unless bad.empty?
    puts "reject: #{bad.size} of the listed programs no longer give#{bad.size == 1 ? 's' : ''} the CRuby answer"
    exit 1
  end
end
