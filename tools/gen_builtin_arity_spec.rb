#!/usr/bin/env ruby

# Generate shared builtin arity facts in src/builtin_arity.inc from local
# CRuby. Method#arity is read directly; positional counts are probed.
# codegen_call.c projects the two independent facts into its three tables.
#
#   ruby tools/gen_builtin_arity_spec.rb            # print the shared rows
#   ruby tools/gen_builtin_arity_spec.rb --write    # regenerate the rows
#   ruby tools/gen_builtin_arity_spec.rb --check    # fail when the source
#                                                   # differs (make arity-spec-check)
#
# The builtin-op rows' argc_min/argc_max (builtin_ops.c) are checked against
# the instance spec table, and the Method#arity table against it too, by
# `spinel --check-bop-arity` (make bop-arity-check-test, in the gate).
#
# Probing technique, per (class, method):
#
#   1. Counts 0..3 are called with nil arguments to locate the true MINIMUM.
#      An outcome other than a "wrong number of arguments" ArgumentError -- a
#      TypeError, a RangeError, success -- proves the COUNT is accepted (the
#      values were the problem). This must run on NON-EMPTY receivers: several
#      C methods take an empty-receiver fast path that returns before the
#      arity check ("".delete never raises), which would hide the method.
#   2. A 99-argument call makes CRuby name the accepted range in its own
#      message ("given 99, expected 0..1"), yielding the MAXIMUM and CRuby's
#      exact wording. The low-side message is captured separately from a
#      (min-1)-argument call, because branch-implemented methods word the two
#      sides differently (Range#first: 0 args is a bare read, 1.. args is
#      "expected 1").
#   3. Every count 0..12 is then VERIFIED against the derived min/max. A
#      method whose accepted set is not one contiguous range (Time.utc takes
#      1..8 OR exactly 10) is left out -- unguarded -- rather than guessed.
#
# The instance surface probed is every public method of each receiver below;
# the class-method surface is the curated list. Anything the probe cannot
# prove is omitted, so the guard the tables drive fires only where CRuby
# itself would raise.
#
# Every method is probed twice: bare, and carrying an inert block ("2.step { }"
# accepts 0 args where the bare call wants a limit; Array#fill drops to 0..2).
# Each row holds both quartets; an unprovable side is the -1 sentinel quartet.

# The libraries below add methods of their own, and a newer gem than the one
# CRuby ships changes them (json's generic to_json and parse arities, time's
# rfc3339), so the tables would depend on what else is installed. Activate the
# default versions first; stop when one cannot be, rather than probe whatever
# loads.
%w[json time].each do |name|
  spec = Gem::Specification.find_all_by_name(name).find(&:default_gem?)
  abort "#{name}: the default gem of this CRuby is not installed" unless spec
  begin
    gem name, spec.version.to_s
  rescue Gem::LoadError => e
    abort "#{name}: cannot activate the default gem: #{e.message}"
  end
end

require "timeout"
require "objspace"
require "tmpdir"
require "fileutils"
require "set"
require "socket"
require "csv"
require "json"
require "base64"
require "digest"
require "stringio"
require "strscan"
require "pathname"

Warning[:deprecated] = false  # probing deprecated arg shapes is the point
$VERBOSE = nil                # and unused blocks, superseded defaults (warn is
                              # silent from here: report with $stderr.puts)

ROOT = File.expand_path("..", __dir__)
SOURCE = File.join(ROOT, "src/builtin_arity.inc")

# Non-empty receivers (see note above), built FRESH per probe: a shared
# receiver is mutated by the probes themselves (StringIO#reopen left every
# later method probing a dead stream, losing its row).
INSTANCE_RECEIVERS = {
  "String" => -> { "ab".dup }, "Integer" => -> { 1 }, "Float" => -> { 1.0 },
  "Symbol" => -> { :a }, "Array" => -> { [1, 2] }, "Hash" => -> { {1 => 2} },
  "Range" => -> { (1..2) }, "Time" => -> { Time.at(0) },
  "NilClass" => -> { nil }, "TrueClass" => -> { true },
  "Rational" => -> { 1r }, "Complex" => -> { 1i }, "Object" => -> { Object.new },
  # native (package-backed) classes: their loose C dispatch dropped excess
  # arguments (StringIO#eof?(1) answered false), so the guard covers them too
  "StringIO" => -> { StringIO.new("ab".dup) },
  "StringScanner" => -> { StringScanner.new("ab") },
  "Pathname" => -> { Pathname.new("a") }, "Set" => -> { Set.new([1, 2]) },
  "Mutex" => -> { Mutex.new },
  # the handle kinds the guard maps by TyKind (emit_builtin_arity_guard): a
  # row must hold for every value of the kind, so Queue's rows are those
  # Queue and SizedQueue agree on (one TyKind stands for both), the IO rows
  # are probed on a File (the surface an IO handle can answer), and Struct
  # and Data instances lose their own members' accessors below
  "Regexp" => -> { /a/ }, "MatchData" => -> { "ab".match(/a/) },
  "Proc" => -> { proc { } }, "Method" => -> { 1.method(:to_s) },
  "Fiber" => -> { Fiber.new { } }, "Thread" => -> { Thread.new { }.join },
  "Queue" => -> { Queue.new([1, 2]) },
  "SizedQueue" => -> { q = SizedQueue.new(4); q << 1; q },
  "ConditionVariable" => -> { ConditionVariable.new },
  # a handle per probe would run the process out of descriptors: close the last
  "File" => -> { ($probe_io&.close rescue nil)
                 $probe_io = File.open("f", "w+"); $probe_io.write("ab"); $probe_io.rewind; $probe_io },
  "Dir" => -> { ($probe_dir&.close rescue nil); $probe_dir = Dir.new(".") },
  "File::Stat" => -> { File.stat(".") },
  "Exception" => -> { RuntimeError.new("x") },
  "Enumerator" => -> { [1, 2].each }, "Random" => -> { Random.new(1) },
  "Struct" => -> { Struct.new(:a).new(1) },
  "Data" => -> { Data.define(:a).new(a: 1) },
  "Class" => -> { Class.new }, "Module" => -> { Module.new },
}

# Names whose accepted counts belong to what the receiver forwards to, not
# to its class: Method#call is its target's, Enumerator#each and to_a hand
# their arguments to the call underneath, Class#new is initialize's. Each
# keeps a row that never fires (the sentinel quartets), so the guard sees the
# class owns the name and does not read Object's row for it -- Proc#=== is
# an Object name too. A probe Struct's or Data's member accessors are the
# receiver's, not the class's, and get no row at all.
FORWARDING = {
  "Proc" => %w[call [] === yield], "Method" => %w[call [] ===],
  "Enumerator" => %w[each to_a entries to_h each_entry reverse_each],
  "Class" => %w[new],
}
PROBE_ARTEFACTS = { "Struct" => %w[a a=], "Data" => %w[a] }

# Private instance methods a class body reaches receiverless, probed like the
# public surface (the unrouted-call gate asks whether the row admits the
# call's count): Module#ruby2_keywords.
PRIVATE_INSTANCE = { "Module" => %w[ruby2_keywords] }

# The surface probed per class: every public instance method (the arity dump
# alone missed Float#div, Integer#step, ...), minus anything that could act
# on the probing process or its I/O.
INSTANCE_METHOD_SKIP = %w[
  exit exit! fork system exec spawn sleep gets readline trap syscall
  display print puts pp p warn require require_relative load autoload
  instance_eval instance_exec class_eval module_eval eval
  taint untaint
  pread pwrite sysread syswrite readpartial read_nonblock write_nonblock
  sysseek ioctl fcntl
  set_encoding_by_bom
]
# pread (with mistyped arguments) and set_encoding_by_bom (with a block)
# each segfault CRuby 4.0.6 itself when probed; both stay off the surface.
# A class's own reader of its in-memory stream is safe to probe, though the
# names are skipped everywhere else (Kernel#gets reads stdin).
PROBE_ANYWAY = { "StringIO" => %w[gets readline], "Mutex" => %w[sleep] }
# (Mutex#sleep on the unlocked probe mutex raises ThreadError before it
# waits, for every count it accepts.)

# Class/module methods: the constructors and module functions whose emitters
# index argv[] unconditionally (File.open with no arguments crashed the
# compiler), the surface of the constants a program names bare, and the
# Kernel functions a bare call reaches. Every probed call is made with nil
# arguments, which Process.spawn, waitpid2 and the socket constructors
# reject before acting. A name that could act on the probing process (fork,
# exec, sleep, Thread.stop) stays in this list for its place in the table but
# is not probed: it goes through CLASS_UNCOUNTED, CLASS_INTROSPECTED or
# CLASS_BELOW_MIN below, and is never called with a count it accepts. (IO.select
# is probed: it only waits, and never gets an IO to wait on.)
# GC.disable is undone by the GC.enable probed right after it.
CLASS_TARGETS = {
  "File"    => %w[open new read write binread binwrite readlines delete unlink
                  rename exist? size basename dirname extname join split expand_path
                  chmod utime umask truncate symlink link readlink realpath realdirpath stat lstat
                  ftype mtime atime ctime empty? zero? identical? absolute_path
                  file? directory? readable? writable? executable? symlink? size?
                  readable_real? writable_real? executable_real?
                  fnmatch fnmatch? owned? grpowned? setuid? setgid? sticky? pipe?
                  socket? blockdev? chardev? world_readable? world_writable? path
                  absolute_path? birthtime chown lchmod lchown mkfifo
                  sysopen select copy_stream foreach],
  # (File's path tests, functions of this module as well)
  "FileTest" => %w[blockdev? chardev? directory? empty? executable? executable_real? exist?
                   file? grpowned? identical? owned? pipe? readable? readable_real? setgid?
                   setuid? size size? socket? sticky? symlink? world_readable? world_writable?
                   writable? writable_real? zero?],
  "Warning" => %w[warn],
  # IO.select probes slowly (a nil-args call waits for the 2 s timeout) but
  # the row it yields is real: a missing-argument call is CRuby's
  # ArgumentError, and the probe never passes an actual IO to wait on.
  # (foreach is listed here: the table's row for it is IO's, where #10119 put it)
  "IO"      => %w[for_fd sysopen new open read write binread binwrite readlines pipe
                  select copy_stream foreach try_convert],
  "Dir"     => %w[new open mkdir rmdir delete unlink entries children glob foreach
                  exist? empty? home pwd getwd each_child chdir],
  "Time"    => %w[at local mktime utc gm now],
  "Hash"    => %w[new try_convert []],
  "Array"   => %w[new try_convert []],
  "String"  => %w[new try_convert],
  "Integer" => %w[sqrt try_convert],
  "Complex" => %w[polar rect rectangular],
  "Math"    => %w[sqrt cbrt sin cos tan asin acos atan atan2 sinh cosh tanh asinh acosh
                  atanh log log2 log10 exp hypot ldexp frexp erf erfc gamma lgamma expm1 log1p],
  "Process" => %w[getpriority setpriority initgroups getrlimit setrlimit getsid kill clock_gettime clock_getres pid ppid
                  uid gid euid egid setproctitle times spawn waitpid2 wait2 wait waitpid
                  exec last_status],
  "Module"  => %w[nesting],
  "Regexp"  => %w[new compile escape quote try_convert last_match union linear_time? timeout],
  "Encoding" => %w[find compatible? list name_list aliases],
  "Random"  => %w[new rand srand bytes new_seed urandom random_number],
  "ENV"     => %w[fetch key? has_key? include? member? assoc rassoc values_at],
  "Kernel"  => %w[format sprintf Integer Float String Array Hash Rational Complex
                  throw catch raise fail rand srand caller lambda proc binding block_given?
                  local_variables global_variables respond_to_missing?],
  # the class-side surface of the constants a program names bare: GC, Fiber
  # and Thread are not classes the compiler declares; a class Struct.new or
  # Data.define answered is keyed StructClass / DataClass
  "GC"      => %w[start stat compact count disable enable stress latest_gc_info],
  "Fiber"   => %w[current yield],
  "Thread"  => %w[current main list pass new stop start fork abort_on_exception
                  report_on_exception report_on_exception= pending_interrupt?
                  handle_interrupt],
  "StructClass" => %w[members keyword_init?],
  "DataClass"   => %w[members],
  "Marshal" => %w[dump load],
  # arity-only probing is safe here: every call is made with nil arguments,
  # which these constructors and entry points reject before acting
  "Signal"  => %w[signame list trap],
  "Socket"  => %w[new getaddrinfo getnameinfo gethostbyname gethostbyaddr pair socketpair gethostname sockaddr_in
                  unpack_sockaddr_in pack_sockaddr_in sockaddr_un pack_sockaddr_un],
  # (BasicSocket's own class methods; for_fd is ahead of IO.for_fd)
  "BasicSocket" => %w[for_fd do_not_reverse_lookup do_not_reverse_lookup=],
  "TCPSocket"  => %w[new open gethostbyname],
  "TCPServer"  => %w[new open],
  "UNIXSocket" => %w[new open],
  "UNIXServer" => %w[new open],
  "UDPSocket"  => %w[new],
  "SizedQueue" => %w[new],
  "Queue"      => %w[new],
  "Base64"  => %w[encode64 decode64 strict_encode64 strict_decode64
                  urlsafe_encode64 urlsafe_decode64],
  "CSV"     => %w[new parse parse_line generate generate_line foreach read readlines open],
  "JSON"    => %w[parse generate dump load pretty_generate],
  "Digest::MD5"    => %w[hexdigest digest base64digest file],
  "Digest::SHA1"   => %w[hexdigest digest base64digest file],
  "Digest::SHA256" => %w[hexdigest digest base64digest file],
  "StringIO"      => %w[new open],
  "StringScanner" => %w[new],
  "Pathname"      => %w[new glob getwd pwd],
}

# CLASS_TARGETS names that are not probed the usual way: a call could act on
# the probing process, or the probe would find nothing to enforce. They keep
# their place in CLASS_TARGETS (the rows follow its order) and take their row
# from Method#arity and Method#parameters instead (CLASS_BELOW_MIN also makes
# two harmless calls, below).
#
# CLASS_UNCOUNTED rows are the never-firing sentinel quartets, like
# FORWARDING's: the method takes any number of arguments, so there is no
# count to guard, but the row tells the guard the class owns the name
# (singleton_methods(false), respond_to?). Every C method of arity -1
# reports [[:rest]], so that check alone proves little: these three are
# harmless to call, so the run also probes them and aborts unless the probe
# finds no count to enforce, which catches a future check in them.
#   Hash.[], Array.[], Regexp.union  variadic constructors, nothing to enforce
#   File.join                        any number of path parts
CLASS_UNCOUNTED = { "Hash" => %w[[]], "Array" => %w[[]], "Regexp" => %w[union], "File" => %w[join] }
# CLASS_UNCOUNTED_UNCALLED rows are the same, for names the probe cannot
# call: the [[:rest]] parameters check is all there is for them. Without the
# row a class value that may be nil (`k = Fiber; k = nil if c; k.yield(5)`)
# found no owner of the name and raised NoMethodError.
#   Thread.start, Thread.fork, Thread.new   spawn a thread
#   Fiber.yield                             raises FiberError from the probe's
#                                           root fiber before it counts anything
CLASS_UNCOUNTED_UNCALLED = { "Thread" => %w[start fork new], "Fiber" => %w[yield] }
# CLASS_BLOCK_ONLY methods take any count, so there is none to guard: their
# row records only what each does with a block, probed as any row's is, from
# no argument up, and its minimum is SP_ARITY_BLOCK_ONLY, which the count
# readers and the boxed class-value dispatch skip (a class that answers the
# name there lowers Dir[] as Dir.glob).
#   Dir.[]   patterns (and keywords): ignores a block, where Dir.glob runs it
CLASS_BLOCK_ONLY = { "Dir" => %w[[]] }
# CLASS_INTROSPECTED rows are read off Method#parameters, which must be
# required positionals only (the accepted count is then exactly their number
# and CRuby words both sides as that number).
#   Thread.stop                      halts the probing thread
#   Thread.report_on_exception=      changes the process's thread reporting
CLASS_INTROSPECTED = { "Thread" => %w[stop report_on_exception=] }
# CLASS_BELOW_MIN entries are safe to call only with fewer arguments than
# their minimum, because CRuby checks the count before acting: the ArgumentError
# is raised before anything happens. Only count 0 is ever called; its message
# names the minimum, and the maximum comes from Method#parameters, which must
# be a lone *rest (unbounded). An accepted count is never called.
#   Process.exec                     replaces the probing process once it
#                                    accepts its arguments
CLASS_BELOW_MIN = { "Process" => %w[exec] }
# CLASS_SANDBOXED entries are probed as usual, with nil arguments, but in a
# forked child in a sandbox with ENV cleared (block_probe_child, below): their
# zero-argument call acts on the probing process.
#   Dir.chdir                        changes to the home directory (the
#                                    child has none: "HOME/LOGDIR not set",
#                                    an accepted count)
CLASS_SANDBOXED = { "Dir" => %w[chdir] }

# A top-level def is a private method of every object, the probe receivers
# included, and a builtin's internals may dispatch to it -- an Enumerator's
# size asks its target for `call` -- so these helpers keep names no
# builtin sends.
def probe_counts(thunk, m, n, block: false)
  r2 = thunk.call
  Timeout.timeout(2) do
    block ? r2.__send__(m, *Array.new(n)) { |*| "a" } : r2.__send__(m, *Array.new(n))
  end
  :ok
rescue ArgumentError => e
  e.message[/wrong number of arguments \(given #{n}, expected ([^)]+)\)/, 1] || :ok
rescue Exception
  :ok  # the count was accepted; the values (or environment) were not
end

def kw_positional?(thunk, m, max, block: false)
  r2 = thunk.call
  Timeout.timeout(2) do
    block ? r2.__send__(m, *Array.new(max), __kwprobe: 1) { |*| "a" } : r2.__send__(m, *Array.new(max), __kwprobe: 1)
  end
  false
rescue ArgumentError => e
  e.message.start_with?("wrong number of arguments (given #{max + 1},")
rescue Exception
  false
end

# block: probe the counts of the block-carrying call ("2.step { }" accepts 0
# args where the bare call wants 1..; Array#fill drops to 0..2). The block
# used is inert but really runs, which is why the probe surface excludes
# anything that could act on the probing process.
def spec_of(recv, m, block: false, private_ok: false)
  sym = m.to_sym
  return nil unless recv.call.respond_to?(sym, private_ok)
  low = (0..3).map { |n| probe_counts(recv, sym, n, block: block) }
  min = low.index(:ok)
  return nil if min.nil?  # needs > 3 required args: not on this surface
  hi = probe_counts(recv, sym, 99, block: block)
  max, hi_exp =
    case hi
    when :ok then [-1, nil]
    when /\A\d+\z/, /\A\d+\.\.\d+\z/ then [hi[/(\d+)\z/, 1].to_i, hi]
    when /\A\d+\+\z/ then [-1, nil]
    else return nil  # keyword-argument wording: leave the method unguarded
    end
  return nil if min == 0 && max == -1  # nothing to enforce
  lo_exp = min > 0 && low[min - 1].is_a?(String) ? low[min - 1] : nil
  # a minimum the probe proved but whose message we could not parse: skip the
  # low side rather than guess a message
  min = 0 if min > 0 && lo_exp.nil?
  return nil if min == 0 && max == -1
  # the spec must predict every count: a gapped acceptance set (Time.utc,
  # String#bytesplice) keeps only its provable LOW side (max unenforced) --
  # every count below min must still be rejected with the same wording
  (0..12).each do |n|
    predicted_ok = n >= min && (max < 0 || n <= max)
    actual = n <= 3 ? low[n] : probe_counts(recv, sym, n, block: block)
    next if (actual == :ok) == predicted_ok
    return nil unless min > 0 && lo_exp
    (0...min).each { |k| return nil if low[k] == :ok }
    return [min, -1, lo_exp, nil]
  end
  [min, max, lo_exp, hi_exp]
end

# The spec of a CLASS_UNCOUNTED* / CLASS_INTROSPECTED method, from the method
# object alone. Anything but the shapes documented there aborts the run,
# rather than record a row the method no longer has.
def declared_spec_of(const, m, kind)
  params = const.method(m).parameters
  if kind != :introspected
    abort "#{const}.#{m} is no longer a lone *rest: #{params.inspect}" unless params == [[:rest]]
    if kind == :uncounted && full_spec_of(-> { const }, m)
      abort "#{const}.#{m} now has a count to enforce: probe it as an ordinary target"
    end
    return [*NO_SPEC, *NO_SPEC]
  end
  abort "#{const}.#{m} is not required positionals only: #{params.inspect}" unless params.all? { |k, _| k == :req }
  n = params.length
  [n, n, (n.to_s if n > 0), n.to_s] * 2
end

# The spec of a CLASS_BELOW_MIN method: the zero-argument call, bare and with
# a block, must raise the count ArgumentError "expected N+" (N > 0); count 0
# is the only count called.
def below_min_spec_of(const, m)
  params = const.method(m).parameters
  abort "#{const}.#{m} is no longer a lone *rest: #{params.inspect}" unless params == [[:rest]]
  sides = [false, true].map do |block|
    begin
      block ? const.__send__(m) { "a" } : const.__send__(m)
    rescue ArgumentError => e
      msg = e.message[/\Awrong number of arguments \(given 0, expected (\d+\+)\)\z/, 1]
      abort "#{const}.#{m}: unexpected zero-argument message #{e.message.inspect}" unless msg && msg.to_i > 0
      next [msg.to_i, -1, msg, nil]
    rescue Exception => e
      abort "#{const}.#{m}: the zero-argument call raised #{e.class}, not the count error: #{e.message}"
    end
    abort "#{const}.#{m} accepted zero arguments: not a below-minimum probe"
  end
  sides.flatten(1)
end

# The bare spec plus the with-block spec in one 10-column row; a side the
# probe could not prove is the -1/NULL sentinel quartet (never fires).
NO_SPEC = [-1, -1, nil, nil]
def full_spec_of(recv, m, private_ok: false)
  bare = spec_of(recv, m, private_ok: private_ok)
  blk = spec_of(recv, m, block: true, private_ok: private_ok)
  return nil if bare.nil? && blk.nil?
  [*(bare || NO_SPEC), *(blk || NO_SPEC)]
end

# What each class-side row's method does with a block, as CRuby was seen to
# (the BAC and BALC rows' last three fields): BU_IGNORES (the call answers as
# without it, and it never runs), BU_IGNORES_WARNS (the same, with a warning),
# BU_RUNS (it runs during the call), BU_RUNS_SELF (it runs with self rebound,
# class_eval-style), BU_KEEPS (the answer reaches it), or BU_UNPROVED (not
# probed, or no call settled it). Then, for BU_RUNS, the values a step yields
# and the class of the first one (NULL where the yields differ). Each count
# the block side accepts, from its minimum up to two more, is called with
# argument tuples from a fixture pool and a Proc that logs its runs.
#
# Unlike the count probes above, these calls pass real values, so they act.
# They never run a command or touch a process:
# - BLOCK_UNPROBED below is never called, whatever the arguments;
# - every call runs in a forked child (block_probe_child), whose cwd is a
#   fresh sandbox directory, with ENV cleared (no HOME to change to, no PATH
#   to find a command on), stdin from the null device and stdout and stderr
#   into the sandbox;
# - the pool's strings are plain relative names, so a method that takes a
#   path acts inside the sandbox, and no string reads as a command, an
#   option, a home directory or a path out of it (checked below).
BLOCK_UNPROBED = {
  # (whole classes: every class method of theirs, under any name)
  "Process" => [:all, "spawns, waits on, signals and ends processes"],
  "Kernel" => [:all, "system, exec, spawn, backticks, fork, exit, abort, syscall and open(\"|cmd\") run " \
                     "commands or end the process; its functions' blocks are the bop_kernel_fn rows'"],
  "Signal" => [:all, "traps and sends signals"],
  "Socket" => [:all, "network"], "BasicSocket" => [:all, "network"], "TCPSocket" => [:all, "network"],
  "TCPServer" => [:all, "network"], "UNIXSocket" => [:all, "network"], "UNIXServer" => [:all, "network"],
  "UDPSocket" => [:all, "network"],
  # (single methods)
  "IO" => [%w[popen select console], "popen runs its argument as a command; select waits; console opens " \
                                     "the terminal and sends it its first argument as a method name"],
  "File" => [%w[select], "select waits"],
  "Thread" => [%w[stop start fork], "stop halts the probing thread; start and fork spawn threads"],
}
# names never called on any class, whatever BLOCK_UNPROBED lists: a class
# that gains one is left unprobed rather than handed a pool string
BLOCK_UNPROBED_NAMES = %w[popen system exec spawn ` fork exit exit! abort syscall kill trap console]
# Dir.chdir's zero-argument form changes to the home directory, outside the
# sandbox: only its counts that take a pool path are called
BLOCK_PATH_COUNTS_ONLY = { "Dir" => %w[chdir] }
BLOCK_POOL_NAMES = %w[f d * r a,b]
BLOCK_POOL_NAMES.each do |s|
  abort "block probe pool: #{s.inspect} is not a plain relative name" if s.empty? || s.match?(%r{[/|~`$;&<>\s\\]}) ||
                                                                       s.start_with?("-", ".")
end
def block_pool = [*BLOCK_POOL_NAMES.first(3), 1, *BLOCK_POOL_NAMES.drop(3), IO.sysopen("f")]
BLOCK_POOL_SIZE = 7
# An instance method's pool: values its receiver (INSTANCE_RECEIVERS) holds, finds or lacks, so that a block run
# only on a hit or only on a miss is seen to run ("ab".sub("a") { }, {1 => 2}.fetch("a") { }): each count's
# tuples are tried until one shows the block running
def inst_block_pool = ["a", 0, 1, BLOCK_POOL_NAMES[0], :a, nil, [1], { 1 => 2 }, 2.0, BLOCK_POOL_NAMES[2]]
INST_BLOCK_POOL_SIZE = 10

def block_unprobed?(cls, m)
  how, = BLOCK_UNPROBED[cls]
  how == :all || (how || []).include?(m) || BLOCK_UNPROBED_NAMES.include?(m)
end

# Run the block in a forked child, in a fresh sandbox under base with ENV
# cleared, and answer its value (Marshal), or nil where the child died or
# outlived the deadline (it is killed). The block rescues what the calls it
# probes raise; anything else it raises is the probe's own bug, and aborts
# the run. The sandbox holds a two-line file f and a directory d with one
# entry.
def block_probe_child(base)
  rd, wr = IO.pipe
  $stdout.flush
  $stderr.flush
  pid = fork do
    rd.close
    dir = File.join(base, "t#{Process.pid}")
    Dir.mkdir(dir)
    File.write(File.join(dir, "f"), "a\nb\n")
    Dir.mkdir(File.join(dir, "d"))
    File.write(File.join(dir, "d", "g"), "x\n")
    Dir.chdir(dir)
    ENV.clear
    $stdin.reopen(File::NULL)
    $stdout.reopen(File.join(dir, "out"), "w")
    $stderr.reopen(File.join(dir, "err"), "w")
    $VERBOSE = false   # (CRuby's default: a block a method ignores with a warning writes it)
    out = begin
      [:ok, yield(dir)]
    rescue Exception => e
      [:harness, e.full_message(highlight: false)]
    end
    wr.write(Marshal.dump(out))
    wr.close
    exit!(0)
  end
  wr.close
  # (one deadline for the answer and the child's exit: a child that stalls
  # after its first write, or at exit, is killed and reaped too)
  deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + 10
  data = +""
  loop do
    left = deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC)
    break data = nil if left <= 0 || !rd.wait_readable(left)
    chunk = rd.read_nonblock(65536, exception: false)
    break if chunk.nil?
    data << chunk if chunk.is_a?(String)
  end
  rd.close
  until Process.wait(pid, Process::WNOHANG)
    next sleep(0.01) if data && Process.clock_gettime(Process::CLOCK_MONOTONIC) < deadline
    data = nil
    Process.kill(:KILL, pid)
    Process.wait(pid)
    break
  end
  return nil unless data && !data.empty?
  kind, value = Marshal.load(data)
  abort "block probe: the probe itself failed in the child:\n#{value}" if kind == :harness
  value
end

# Remove the sandboxes, a probed chmod's unreadable directories included
# (symlinks are left as they are: their targets may lie outside).
def block_sandbox_remove(base)
  require "find"
  Find.find(base) { |p| File.chmod(0o700, p) if File.directory?(p) && !File.symlink?(p) }
  FileUtils.rm_rf(base)
end

# Does the answer reach the Proc (depth 3)? Not through a Thread or a Fiber:
# a live one's frames reach every Proc in scope (Thread.current would read as
# keeping the block).
def block_reaches?(root, target, depth = 3)
  seen = {}.compare_by_identity
  frontier = [root]
  depth.times do
    nxt = []
    frontier.each do |o|
      next if seen[o] || o.is_a?(Thread) || o.is_a?(Fiber)
      seen[o] = true
      return true if o.equal?(target)
      (ObjectSpace.reachable_objects_from(o) || []).each { |x| nxt << x unless x.is_a?(ObjectSpace::InternalObjectWrapper) }
    end
    frontier = nxt
  end
  frontier.any? { |o| o.equal?(target) && !o.is_a?(Thread) && !o.is_a?(Fiber) }
end

# One call of const.m with pool tuple ix at count n, with the logging Proc
# (blk) or without: [outcome, runs, kept, answer's class, warned], where a
# run is [values, first value's class, self rebound]. A call whose child died
# or that outlived its deadline is made again, up to three times: on a loaded
# machine that is the machine's slowness, not the method's answer, and a
# verdict read from it would make the table differ from run to run.
def block_probe_call(base, const, m, n, ix, blk, inst = false)
  out = nil
  3.times do
    out = block_probe_once(base, const, m, n, ix, blk, inst)
    break unless out[0] == :died || out[0] == "Timeout::Error"
  end
  out
end
# (inst: const is an instance receiver's thunk, called for a fresh receiver in the child)
def block_probe_once(base, const, m, n, ix, blk, inst = false)
  block_probe_child(base) do |dir|
    args = (inst ? inst_block_pool : block_pool).repeated_permutation(n).first(ix + 1)[ix]
    log = []
    me = self
    pr = proc { |*a| log << [a.size, a.first.class.name, !equal?(me)]; nil }
    begin
      recv = inst ? const.call : const
      r = Timeout.timeout(2) { blk ? recv.public_send(m, *args, &pr) : recv.public_send(m, *args) }
    rescue Exception => e
      next [e.class.name, log, false, nil, false]
    end
    $stderr.flush
    [:ok, log, blk && block_reaches?(r, pr), r.class.name, !File.empty?(File.join(dir, "err"))]
  end || [:died, [], false, nil, false]
end

# (inst: an instance method, const its receiver's thunk, and fewer tuples a count: there are four times the rows)
def block_use_of(base, cls, const, m, bmin, bmax, inst = false)
  return [:BU_UNPROVED, 0, nil] if bmin < 0 || (inst ? BLOCK_UNPROBED_NAMES.include?(m) : block_unprobed?(cls, m))
  hi = bmax < 0 || bmax > bmin + 2 ? bmin + 2 : bmax
  lo = BLOCK_PATH_COUNTS_ONLY.fetch(cls, []).include?(m) ? [bmin, 1].max : bmin
  verdicts = []
  ys = []
  (lo..hi).each do |n|
    v = nil
    [inst ? INST_BLOCK_POOL_SIZE**n : BLOCK_POOL_SIZE**n, inst ? 24 : 80].min.times do |ix|
      r, log, kept, rcls, warned = block_probe_call(base, const, m, n, ix, true, inst)
      next unless r == :ok || !log.empty?
      v = if log.any? { |l| l[2] } then :BU_RUNS_SELF
          elsif !log.empty? then ys.concat(log); :BU_RUNS
          elsif kept then :BU_KEEPS
          else
            # the block did not run: an ignore only where the blockless call
            # answers a value of the same class (Dir.glob("none") with a block
            # answers nil, an iterator that ran zero times, and [] without);
            # the class, not the value, which may differ from call to call
            # (Time.now, GC.stat) and would leave the table unreproducible
            # (and, of an instance method, not an Enumerator: the walk does not see a block it holds through
            # the enumerator's internals, [].chunk { } read as ignoring it)
            r0, _, _, rcls0, = block_probe_call(base, const, m, n, ix, false, inst)
            enum = inst && rcls && (Object.const_get(rcls) <= Enumerator rescue false)
            r0 == :ok && rcls0 == rcls && !enum ? (warned ? :BU_IGNORES_WARNS : :BU_IGNORES) : :unsettled
          end
      # (an instance method's call that did not settle it, 1.upto(0) { } against its Enumerator, leaves the
      # count's other tuples to: 1.upto(1) runs it)
      next v = nil if inst && v == :unsettled
      break unless v == :BU_IGNORES || v == :BU_IGNORES_WARNS
    end
    verdicts << v if v
  end
  # the strongest use any count showed; an ignore only where every count that
  # answered ignored it
  use = %i[BU_RUNS_SELF BU_KEEPS BU_RUNS unsettled].find { |x| verdicts.include?(x) } ||
        (verdicts.include?(:BU_IGNORES_WARNS) ? :BU_IGNORES_WARNS : verdicts.include?(:BU_IGNORES) ? :BU_IGNORES : :BU_UNPROVED)
  return [:BU_UNPROVED, 0, nil] if use == :unsettled
  return [use, 0, nil] unless use == :BU_RUNS
  counts = ys.map(&:first).uniq
  firsts = ys.map { |y| y[1] }.uniq
  [use, counts.size == 1 ? counts[0] : -1, firsts.size == 1 ? firsts[0] : nil]
end

if $PROGRAM_NAME == __FILE__
# ver names this run's CRuby in the messages only. The header says CRuby 4.0:
# the tables do not depend on the patch release, so a check run on another
# patch release of 4.0 must not fail on it.
ver = RUBY_DESCRIPTION.split(" (").first

# Probe inside a throwaway directory: the Pathname receiver is the relative
# path "a", and its rmtree / delete / mkdir / write probes act on the real
# filesystem -- run anywhere else they would destroy an unrelated "./a".
PROBE_DIR = Dir.mktmpdir("arity_probe")
Dir.chdir(PROBE_DIR)
probe_pid = Process.pid
at_exit { FileUtils.rm_rf(PROBE_DIR) if Process.pid == probe_pid }

inst = []
inst_blk_names = []
INSTANCE_RECEIVERS.each do |cls, thunk|
  recv = thunk.call
  meths = recv.public_methods.map(&:to_s).sort -
          (INSTANCE_METHOD_SKIP - PROBE_ANYWAY.fetch(cls, [])) -
          FORWARDING.fetch(cls, []) - PROBE_ARTEFACTS.fetch(cls, [])
  # Object's universal surface is carried by the "Object" rows; the per-class
  # rows keep only what the class itself (or its non-Object ancestry) defines,
  # so the table stays deduplicated and the guard falls back explicitly.
  # Probe subclasses still inherit their family's own methods: the owner,
  # rather than the probe class's direct definitions, decides that boundary.
  unless cls == "Object"
    meths.reject! { |m| Object.ancestors.include?(recv.method(m).owner) }
  end
  meths.each do |m|
    s = full_spec_of(thunk, m)
    inst << [cls, m, *s] if s
    # (every name the class has is probed for its block, a count row or not: start_with? takes any count;
    # 0 up to two more where the block side's counts are not proved)
    # (not a library's method written in Ruby, csv's to_csv, nor one json's generator mixes into the core
    # classes, to_json: the program's copy of the library answers for its block, and a super into it is that
    # copy's)
    meth = recv.method(m)
    loc = meth.source_location
    next if (loc && !loc[0].start_with?("<internal:")) || meth.owner.name.to_s.start_with?("JSON::")
    inst_blk_names << [cls, m, s && s[4] >= 0 ? s[4] : 0, s && s[4] >= 0 ? s[5] : -1] unless cls == "SizedQueue"
  end
  PRIVATE_INSTANCE.fetch(cls, []).each do |m|
    s = full_spec_of(thunk, m, private_ok: true)
    inst << [cls, m, *s] if s
  end
  FORWARDING.fetch(cls, []).each { |m| inst << [cls, m, *NO_SPEC, *NO_SPEC] }
end
# one TyKind stands for Queue and SizedQueue both: keep the rows they agree
# on, and where SizedQueue's counts take in Queue's (push's non_block flag:
# 1 against 1..2), SizedQueue's row, which fires only for a count neither
# class takes
def spec_covers(wide, narrow)
  [0, 4].all? do |o|
    wmin, wmax, nmin, nmax = wide[o], wide[o + 1], narrow[o], narrow[o + 1]
    next wmin < 0 if nmin < 0
    wmin >= 0 && wmin <= nmin && (wmax < 0 || (nmax >= 0 && nmax <= wmax))
  end
end
# KIND_CLASSES: the classes one TyKind's rows stand for; a keyword fact
# (BAK, below) holds for such a row only where it holds on each class, at
# that class's own counts (SizedQueue#push takes timeout:, Queue#push none)
KIND_CLASSES = { "Queue" => %w[Queue SizedQueue] }
kind_specs = inst.select { |r| KIND_CLASSES.each_value.any? { |ks| ks.include?(r[0]) } }.to_h { |r| [r[0, 2], r[2..]] }
sized = inst.select { |r| r[0] == "SizedQueue" }.to_h { |r| [r[1], r[2..]] }
inst.reject! { |r| r[0] == "SizedQueue" }
inst.map! do |r|
  next r unless r[0] == "Queue"
  s = sized[r[1]]
  next nil unless s
  next r if s == r[2..]
  spec_covers(s, r[2..]) ? ["Queue", r[1], *s] : nil
end
inst.compact!


CLASS_CONSTANTS = {
  "StructClass" => Struct.new(:a), "DataClass" => Data.define(:a),
}
cm = []
CLASS_TARGETS.each do |cls, meths|
  const = CLASS_CONSTANTS.fetch(cls) { Object.const_get(cls) }
  thunk = -> { const }
  meths.each do |m|
    declared = [[CLASS_UNCOUNTED, :uncounted], [CLASS_UNCOUNTED_UNCALLED, :uncounted_uncalled],
                [CLASS_INTROSPECTED, :introspected]].find { |t, _| t.fetch(cls, []).include?(m) }
    s = if CLASS_BELOW_MIN.fetch(cls, []).include?(m) then below_min_spec_of(const, m)
        elsif CLASS_SANDBOXED.fetch(cls, []).include?(m)
          sandbox = Dir.mktmpdir("arity_sandbox")
          begin
            got = block_probe_child(sandbox) { [full_spec_of(thunk, m)] }
          ensure
            block_sandbox_remove(sandbox)
          end
          abort "#{cls}.#{m}: the sandboxed count probe died" unless got
          got[0]
        elsif declared then declared_spec_of(const, m, declared[1])
        else full_spec_of(thunk, m, private_ok: cls == "Kernel")
        end
    cm << [cls, m, *s] if s
  end
end
# The class methods whose keyword hash is one more positional (BACK): a
# fixed Method#arity and no keyword parameters, as BasicSocket.for_fd(fd)
# has, so `BasicSocket.for_fd(1, autoclose: false)` passes two arguments;
# else, where a side's maximum is proved, the instance side's keyword probe
# on each such side (File.basename(p, s, a: 1): given 3, expected 1..2).
# KW_PASSTHROUGH methods, of a class or its instances, take one keyword and
# pass a hash with any other key as one more positional, so the probe's
# unknown key reads as a method that takes none: they keep no BACK or BAK
# row but a BAKT row naming the keyword and the side's most positionals,
# and the run aborts if one stops taking it (an unborn Fiber checks the
# arguments before it refuses the raise). Thread#raise takes cause: too, but
# counts its arguments only on a live thread (a dead one answers nil for any
# count), so no fact counts it.
#   Kernel.raise, Kernel.fail, Fiber#raise        cause:
KW_PASSTHROUGH = {
  ["Kernel", :class] => { "raise" => :cause, "fail" => :cause },
  ["Fiber", :instance] => { "raise" => :cause },
}
KW_PASSTHROUGH.each do |(cls, side), ms|
  ms.each do |m, key|
    recv = side == :class ? Object.const_get(cls) : INSTANCE_RECEIVERS.fetch(cls).call
    r = begin
      recv.__send__(m, RuntimeError, "a", nil, key => nil)
    rescue ArgumentError => e
      e
    rescue Exception
      nil
    end
    abort "#{cls} #{m} no longer takes #{key}: beside its most positionals" if r.is_a?(ArgumentError)
  end
end
cmkw = cm.select do |cls, m, min, max, _, _, bmin, bmax|
  next false if KW_PASSTHROUGH.fetch([cls, :class], {}).key?(m)
  const = CLASS_CONSTANTS.fetch(cls) { Object.const_get(cls) }
  meth = const.method(m)
  next false if meth.parameters.any? { |kind, _| %i[key keyreq keyrest].include?(kind) }
  next true if meth.arity >= 0
  sides = [[min, max, false], [bmin, bmax, true]].select { |lo, hi, _| lo >= 0 && hi >= 0 }
  !sides.empty? && sides.all? { |_, hi, blk| kw_positional?(-> { const }, m.to_sym, hi, block: blk) }
end
# The libraries whose methods on a builtin class Spinel answers from the
# library's builtin-op rows (io/console: IO#winsize, IO.console). Each is
# loaded after the core surface above is probed, and what it adds -- the
# public methods a probe receiver answers after the require and not before,
# and the class methods a class itself defines then -- is probed and written
# as BAL (instance) and BALC (class) rows that name the library first. Only
# the count check reads them, for a program that requires the library
# (builtin_library_fact_holds); the core tables (names, reflection) stay the
# core's.
LIBRARIES = %w[io/console]
lib = []
libc = []
LIBRARIES.each do |feature|
  inst_before = INSTANCE_RECEIVERS.to_h { |cls, thunk| [cls, thunk.call.public_methods] }
  consts = CLASS_TARGETS.keys.to_h { |cls| [cls, CLASS_CONSTANTS.fetch(cls) { Object.const_get(cls) }] }
  cls_before = consts.transform_values(&:public_methods)
  require feature
  INSTANCE_RECEIVERS.each do |cls, thunk|
    added = thunk.call.public_methods - inst_before[cls]
    (added.map(&:to_s).sort - INSTANCE_METHOD_SKIP).each do |m|
      s = full_spec_of(thunk, m)
      lib << [feature, cls, m, *s] if s
    end
  end
  consts.each do |cls, const|
    added = (const.public_methods - cls_before[cls]).select { |m| const.method(m).owner == const.singleton_class }
    added.map(&:to_s).sort.each do |m|
      s = full_spec_of(-> { const }, m)
      libc << [feature, cls, m, *s] if s
    end
  end
end

# The block-use facts of the class-side rows (BLOCK_UNPROBED above)
block_base = Dir.mktmpdir("block_use")
inst_blk = []
begin
  cm.map! do |r|
    r + block_use_of(block_base, r[0], CLASS_CONSTANTS.fetch(r[0]) { Object.const_get(r[0]) }, r[1], r[6], r[7])
  end
  libc.map! { |r| r + block_use_of(block_base, r[1], Object.const_get(r[1]), r[2], r[7], r[8]) }
  # (and each instance row's, on a fresh receiver of the probe's per call: BAB rows, the proved ones; a row of
  # a forwarding name, whose block is its target's, keeps none)
  inst_blk_names.each do |r|
    next if FORWARDING.fetch(r[0], []).include?(r[1])
    receiver = INSTANCE_RECEIVERS.fetch(r[0])
    # A valid String never yields to scrub's block.
    receiver = -> { +"a\xffb" } if r[0] == "String" && r[1] == "scrub"
    use = block_use_of(block_base, r[0], receiver, r[1], r[2], r[3], true)
    inst_blk << [r[0], r[1], *use] unless use[0] == :BU_UNPROVED
  end
  CLASS_BLOCK_ONLY.each do |cls, ms|
    at = cm.rindex { |r| r[0] == cls } + 1
    ms.each_with_index do |m, i|
      use = block_use_of(block_base, cls, Object.const_get(cls), m, 0, -1)
      cm.insert(at + i, [cls, m, :SP_ARITY_BLOCK_ONLY, -1, nil, nil, -1, -1, nil, nil, *use])
    end
  end
ensure
  # (an abort, a probe's own failure among them, removes the sandboxes too)
  block_sandbox_remove(block_base)
end
# The Kernel functions that take any number of arguments and no keywords
# (BACK too): CRuby passes the keyword hash as one more argument, which
# the probe sees in the function's answer or its output (the output
# functions are probed with $stdout swapped), where a function that takes
# keywords raises "unknown keyword". The probe passes no argument, then a
# "%p" (format's). It runs after the libraries' probe: pp loads io/console.
KERNEL_KW_UNBOUNDED = %w[format sprintf p pp puts print]
def kw_hash_positional?(m, need)
  out, $stdout = $stdout, StringIO.new
  r = Kernel.__send__(m, *Array.new(need, "%p"), __kwprobe: 1)
  ($stdout.string + r.inspect).include?("__kwprobe")
rescue Exception
  false
ensure
  $stdout = out
end
KERNEL_KW_UNBOUNDED.each do |m|
  next if cmkw.any? { |r| r[0, 2] == ["Kernel", m] }
  cmkw << ["Kernel", m] if (0..1).any? { |need| kw_hash_positional?(m, need) }
end

# Method#arity of each class's OWN public instance methods, read straight off
# CRuby rather than probed (a C method that counts its own arguments reads
# -1 here; the spec tables above hold what it accepts), plus the Kernel
# functions the receiverless `method(:name)` wrapper binds under "Kernel".
ARITY_CLASSES = %w[String Integer Float Array Hash Symbol Range Time]
ARITY_KERNEL = %w[String Integer Float Array Rational Complex puts print p pp]
# Method#parameters of the same methods, read off instance_method by the
# class or module that defines each (Method#owner), and whether its
# source_location is nil (a method CRuby writes in C): the classes' own,
# the Kernel functions above, and the public methods of the modules a
# builtin class has its other methods from
PARAM_MODULES = %w[Numeric Comparable Kernel BasicObject]

# read in a fresh interpreter with no gems: the libraries this probe loads
# add methods of their own (csv's String#parse_csv, time's Time#httpdate)
require "rbconfig"
arity_src = <<~RUBY
  #{ARITY_CLASSES.inspect}.each do |cls|
    k = Object.const_get(cls)
    k.public_instance_methods(false).sort.each { |m| puts [cls, m, k.instance_method(m).arity].join("\\t") }
  end
  #{ARITY_KERNEL.inspect}.each { |m| puts ["Kernel", m, Kernel.instance_method(m).arity].join("\\t") }
  enc = ->(k, m) do
    um = k.instance_method(m)
    ps = um.parameters.map { |kind, name| name ? "\#{kind}:\#{name}" : kind.to_s }.join(" ")
    puts ["P", k, m, ps, um.source_location.nil? ? 1 : 0].join("\\t")
  end
  #{ARITY_CLASSES.inspect}.each { |cls| k = Object.const_get(cls); k.public_instance_methods(false).sort.each { |m| enc.(k, m) } }
  #{PARAM_MODULES.inspect}.each do |mod|
    k = Object.const_get(mod)
    ms = k.public_instance_methods(false)
    ms |= #{ARITY_KERNEL.inspect}.map(&:to_sym) if k == Kernel
    ms.sort.each { |m| enc.(k, m) }
  end
RUBY
dump = IO.popen([RbConfig.ruby, "--disable-gems", "-e", arity_src], &:read).lines.map { |l| l.chomp.split("\t", -1) }
abort "Method#arity dump failed" unless $?.success? && !dump.empty?
params, arity_all = dump.partition { |r| r[0] == "P" }
arity_all.map! { |c, m, a| [c, m, a.to_i] }
kernel_arity, arity = arity_all.partition { |r| r[0] == "Kernel" }
# The instance methods whose keyword hash is one more positional (BAK): the
# keyword probe on each side whose maximum is proved; or a fixed arity and
# no keyword parameters where no Method#arity row says so (a module's
# method: Comparable#between?, Enumerable#each_slice); on each class a
# KIND_CLASSES row stands for, and never for a KW_PASSTHROUGH method
arity_rows = arity.to_h { |c, m, a| [[c, m], a] }
row_kw_positional = lambda do |cls, m, min, max, bmin, bmax|
  sides = [[min, max, false], [bmin, bmax, true]].select { |lo, hi, _| lo >= 0 && hi >= 0 }
  thunk = INSTANCE_RECEIVERS.fetch(cls)
  next false if sides.empty?
  meth = (thunk.call.method(m) rescue nil)
  if meth && meth.arity >= 0
    next !arity_rows.key?([cls, m]) && meth.parameters.none? { |kind, _| %i[key keyreq keyrest].include?(kind) }
  end
  sides.all? { |_, hi, blk| kw_positional?(thunk, m.to_sym, hi, block: blk) }
end
kwpos = inst.select do |cls, m, min, max, _, _, bmin, bmax|
  next false if KW_PASSTHROUGH.fetch([cls, :instance], {}).key?(m)
  next row_kw_positional.(cls, m, min, max, bmin, bmax) unless KIND_CLASSES.key?(cls)
  KIND_CLASSES[cls].all? do |k|
    s = kind_specs[[k, m]]
    s && row_kw_positional.(k, m, s[0], s[1], s[4], s[5])
  end
end
# A library's instance methods whose keyword hash is one more positional
# (BALK, its library first), by BAK's rule, probed with the library loaded:
# io/console's IO#winsize takes none, so `$stdout.winsize(a: 1)` passes one
# argument. A library's class methods (BALC) have no count to check.
libkw = lib.select { |_, cls, m, min, max, _, _, bmin, bmax| row_kw_positional.(cls, m, min, max, bmin, bmax) }
# Keep both facts where available; introspection is not an acceptance rule.
# Retain Method#arity order, including the receiverless Kernel wrappers.
counts = inst.to_h { |r| [r[0, 2], r[2..]] }
out = <<~C
  /* Generated by tools/gen_builtin_arity_spec.rb from CRuby 4.0: do not edit;
     add a new method to the generator's lists and regenerate with --write.
     Method#arity and accepted positional counts are independent facts.
     BAI carries both, BAM only Method#arity, BAS only instance counts,
     and BAC class/module counts; BAL and BALC are a library's instance
     and class counts, its name first. BACK names the class methods whose
     keyword hash counts as a positional (no keywords), BALK a library's
     instance methods whose hash does, its name first; BAKT a method that
     takes one keyword and counts a hash with any other key as a
     positional, 1 for a class method, then its most positionals. -1 maxima are unbounded; NULL messages
     and unproved -1 minima never reject a call. Block counts are separate.
     BAC and BALC end with what the method does with a block (BlockUse),
     then, where it runs it, the values a step yields (-1: they differ)
     and the first one's class (NULL: it differs); a minimum of
     SP_ARITY_BLOCK_ONLY marks a row that records only that. BAB is the
     same of an instance method, where the probe proved it, on a fresh
     receiver of the class's per call; no BAB row: not proved. */
  #ifndef BAB
  #define BAB(...)
  #define SP_BAB_DEFAULTED
  #endif
  /*
     Kernel Method#arity describes receiverless method(:name) wrappers.
     BAP is Method#parameters by the class or module that defines the
     method, as "kind[:name]" entries separated by spaces, and 1 where its
     source_location is nil (CRuby writes it in C). */
C
render = ->(tag, values) do
  fields = values.map { |v| v.nil? ? "NULL" : v.is_a?(String) ? v.dump : v.to_s }
  out << "#{tag}(#{fields.join(",")})\n"
end
(arity + kernel_arity).each do |r|
  spec = counts.delete(r[0, 2])
  render.(spec ? "BAI" : "BAM", spec ? r + spec : r)
end
inst.each { |r| render.("BAS", r) if counts.key?(r[0, 2]) }
cm.each { |r| render.("BAC", r) }
lib.each { |r| render.("BAL", r) }
libc.each { |r| render.("BALC", r) }
kwpos.each { |r| render.("BAK", r[0, 2]) }
cmkw.each { |r| render.("BACK", r[0, 2]) }
libkw.each { |r| render.("BALK", r[0, 3]) }
inst_blk.each { |r| render.("BAB", r) }
KW_PASSTHROUGH.each do |(cls, side), ms|
  ms.each do |m, key|
    row = (side == :class ? cm : inst).find { |r| r[0] == cls && r[1] == m }
    abort "#{cls} #{m}: a KW_PASSTHROUGH method needs its counts" unless row && row[3] >= 0
    render.("BAKT", [cls, m, key.to_s, side == :class ? 1 : 0, row[3]])
  end
end
params.each { |_, k, m, ps, cside| render.("BAP", [k, m, ps, cside.to_i]) }
out << "#ifdef SP_BAB_DEFAULTED\n#undef BAB\n#undef SP_BAB_DEFAULTED\n#endif\n"
summary = "#{arity.length + kernel_arity.length} Method#arity + #{inst.length} instance + #{cm.length} class-method + #{lib.length + libc.length} library + #{params.length} parameters entries"
if ARGV.include?("--check")
  # the private-Kernel list the compiler and the runtime share is held to CRuby's
  listed = File.read(File.join(__dir__, "../lib/sp_kernel_private.h")).scan(/X\("([^"]+)"\)/).flatten
  stray = listed - Kernel.private_instance_methods.map(&:to_s)
  abort "lib/sp_kernel_private.h names methods #{ver}'s Kernel does not define private: #{stray.join(", ")}" unless stray.empty?
  if File.read(SOURCE) == out
    $stderr.puts "arity facts match #{ver}: #{summary}"
    exit 0
  end
  require "tempfile"
  Tempfile.create("arity") do |f|
    f.write(out)
    f.flush
    system("diff", "-u", "--label", "src/builtin_arity.inc", "--label", "regenerated", SOURCE, f.path)
  end
  abort "arity facts drifted from #{ver}: rerun tools/gen_builtin_arity_spec.rb --write"
elsif ARGV.include?("--write")
  File.write(SOURCE, out)
  $stderr.puts "wrote #{summary} into #{SOURCE}"
else
  puts out
  $stderr.puts summary
end
end
