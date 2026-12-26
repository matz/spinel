#!/usr/bin/env perl
# method_table_check.pl -- the per-program part of tools/method_table_check.sh:
# one long-lived worker for each job, each compiling the programs handed to it
# one at a time, the largest first, so that no worker is left alone at the end.
#
#   perl tools/method_table_check.pl <jobs> <out dir> <list file>
#
# The environment carries the rest (method_table_check.sh sets it):
#   MTC_SPINEL   bin/spinel
#   MTC_ROOT     the tree's root (the --file-prefix-map and the hashes' names)
#   MTC_LIMIT    seconds of CPU each compile may use (0: none)
#   MTC_WRAPPER  a time-limit wrapper to run the compile under instead
#                (METHOD_TABLE_CHECK_TIMEOUT given), as `<wrapper> <limit> spinel ...`
#   MTC_HASHES   1: write the hash lines (and the C, to hash it)
#   MTC_NAMES    the identifiers file (METHOD_TABLE_CHECK_NAMES), or empty
#   MTC_SCRATCH  the directory for the C (one subdirectory per worker)
#   MTC_TIMES    1: write each program's CPU seconds (its compiles' user and
#                system time, the run without the flag included)
#
# Each worker writes, in <out dir>:
#   diag.<k>   "<program>: <line>" for each method-table-check line of a
#              compile and for a status other than ok
#   hash.<k>   "<program> <exit status> <hash of its C> <hash of its output>"
#   named.<k>  "<program> <identifiers>" for a program whose C names one
#   count.<k>  the number of programs it compiled
#   time.<k>   "<program> <CPU seconds>" (MTC_TIMES)
# The only processes started for a program are spinel itself (and, when the
# flag fails it, spinel once more without the flag). The CPU limit is set in
# the child before it execs spinel, as build/spinel-timeout does: SIGXCPU at
# the limit, SIGKILL 2 s later, and a clock backstop of 6 times the limit;
# either ends the compile with status 124.
use strict;
use warnings;
no warnings 'exec';   # (each exec is followed by the _exit of a child whose exec failed)
use POSIX qw(:sys_wait_h _exit);
use Digest::MD5 qw(md5_hex);
use IO::Handle;
use Config;

my ($jobs, $outdir, $listfile) = @ARGV;
die "usage: method_table_check.pl <jobs> <out dir> <list file>\n" unless defined $listfile;
$jobs = 1 if $jobs !~ /^\d+$/ || $jobs < 1;
my $sp = $ENV{MTC_SPINEL} or die "MTC_SPINEL unset\n";
my $root = $ENV{MTC_ROOT} or die "MTC_ROOT unset\n";
my $limit = $ENV{MTC_LIMIT} // 300;
$limit = 0 if $limit !~ /^\d+$/;
my $wrapper = $ENV{MTC_WRAPPER} // '';
my $hashes = ($ENV{MTC_HASHES} // '') eq '1';
my $namesf = $ENV{MTC_NAMES} // '';
my $scratch = $ENV{MTC_SCRATCH} or die "MTC_SCRATCH unset\n";
my $times = ($ENV{MTC_TIMES} // '') eq '1';
my $cpu_sum = 0;   # (the CPU seconds of the runs of the program at hand)
use constant WALL_FACTOR => 6;

# the programs, the largest first (the last ones to finish are then small)
open(my $lf, '<', $listfile) or die "cannot read $listfile: $!\n";
my @paths = grep { length } map { chomp; $_ } <$lf>;
close $lf;
my %size = map { $_ => (-s $_ // 0) } @paths;
my $i = 0;
my %order = map { $_ => $i++ } @paths;
@paths = sort { $size{$b} <=> $size{$a} || $order{$a} <=> $order{$b} } @paths;

# the identifiers: a word of the C is looked up; one that is not a word is searched for
my (%name, @oddnames);
if ($namesf ne '') {
  open(my $nf, '<', $namesf) or die "cannot read $namesf: $!\n";
  while (my $l = <$nf>) {
    chomp $l;
    next if $l eq '';
    if ($l =~ /^\w+$/a) { $name{$l} = 1 } else { push @oddnames, $l }
  }
  close $nf;
}

# setrlimit(RLIMIT_CPU) in the child: the system call where its number is known,
# a shell's ulimit (which then execs spinel in the same process) elsewhere
my $sys_setrlimit;
if ($^O eq 'linux') {
  $sys_setrlimit = 160 if $Config{archname} =~ /^x86_64/;
  $sys_setrlimit = 164 if $Config{archname} =~ /^aarch64/;
}
sub limit_and_exec {
  my @cmd = @_;
  if ($wrapper ne '') { exec { $wrapper } $wrapper, $limit, @cmd; _exit(127) }
  if ($limit > 0) {
    if (defined $sys_setrlimit) {
      # struct rlimit { rlim_t cur, max }: soft at the limit, hard 2 s later
      my $rl = pack('QQ', $limit, $limit + 2);
      syscall($sys_setrlimit, 0 + 0, $rl);   # RLIMIT_CPU is 0 on Linux
    } else {
      my $h = $limit + 2;
      exec { '/bin/sh' } 'sh', '-c', "ulimit -t $h 2>/dev/null; ulimit -S -t $limit 2>/dev/null; exec \"\$@\"", 'sh', @cmd;
      _exit(127);
    }
  }
  exec { $cmd[0] } @cmd;
  _exit(127);
}

# run <output file> <cmd...>: the command's stdout and stderr into the file, stdin
# from /dev/null; its status as the shell gives it (124 for a limit)
sub run {
  my ($outf, @cmd) = @_;
  my @t0 = POSIX::times();
  my $pid = fork();
  die "fork: $!\n" unless defined $pid;
  if ($pid == 0) {
    open(STDIN, '<', '/dev/null');
    open(STDOUT, '>', $outf) or _exit(127);
    open(STDERR, '>&', \*STDOUT) or _exit(127);
    limit_and_exec(@cmd);
  }
  my ($st, $reaped) = (0, 0);
  if ($limit > 0 && $wrapper eq '') {
    # (perl restarts a waitpid a signal cut short: the handler's die is what ends the wait)
    eval {
      local $SIG{ALRM} = sub { die "alarm\n" };
      alarm($limit * WALL_FACTOR);
      my $r = waitpid($pid, 0);
      alarm(0);
      if ($r == $pid) { $st = $?; $reaped = 1 }
    };
    alarm(0);
  } else {
    waitpid($pid, 0); $st = $?; $reaped = 1;
  }
  my @t1 = POSIX::times();
  my $tick = POSIX::sysconf(POSIX::_SC_CLK_TCK()) || 100;
  my $cpu = (($t1[3] + $t1[4]) - ($t0[3] + $t0[4])) / $tick;
  $cpu_sum += $cpu;
  if (!$reaped) {
    kill 'TERM', $pid;
    select(undef, undef, undef, 0.1);
    kill 'KILL', $pid;
    waitpid($pid, 0);
    $cpu = ((POSIX::times())[3] + (POSIX::times())[4] - ($t0[3] + $t0[4])) / $tick;
    append($outf, sprintf("spinel-timeout: the clock limit of %d s (%d x the %d s CPU limit) passed after %.1f s of CPU: killed\n",
                          $limit * WALL_FACTOR, WALL_FACTOR, $limit, $cpu));
    return 124;
  }
  return $st >> 8 if WIFEXITED($st);
  if (WIFSIGNALED($st)) {
    my $sig = WTERMSIG($st);
    if ($limit > 0 && $wrapper eq '' && ($sig == POSIX::SIGXCPU() || ($sig == POSIX::SIGKILL() && $cpu >= $limit))) {
      append($outf, sprintf("spinel-timeout: the CPU limit of %d s passed (%.1f s of CPU used): killed\n", $limit, $cpu));
      return 124;
    }
    return 128 + $sig;
  }
  return 1;
}
sub append { my ($f, $s) = @_; open(my $h, '>>', $f) or return; print $h $s; close $h }
sub slurp {
  my ($f) = @_;
  open(my $h, '<:raw', $f) or return undef;
  local $/; my $s = <$h>; close $h;
  return $s // '';
}

# one program: its lines into the worker's files
my $rootq = quotemeta("$root/");
sub one {
  my ($path, $dir, $fh) = @_;
  my $mode = $path =~ m{^test/promote_[^/]*\.rb$} ? '--int-overflow=promote' : '--int-overflow=raise';
  my $outf = "$dir/out";
  my ($rc, $out);
  $cpu_sum = 0;
  if ($hashes) {
    my $c = "$dir/c.c";
    unlink $c;
    $rc = run($outf, $sp, '-c', '--no-line-map', $mode, '--method-table-check', '--file-prefix-map', "$root=/spinel", $path, '-o', $c);
    $out = slurp($outf) // '';
    my $hc = 'none';
    my $csrc = -f $c ? slurp($c) : undef;
    if (defined $csrc) {
      # the C as every tree writes it: no #line lines, the root left in it and the
      # build of spinel in RUBY_DESCRIPTION written as names
      my $n = $csrc;
      $n =~ s/^#line [^\n]*\n//mg;
      $n =~ s/^#line [^\n]*\z//m;
      $n =~ s/$rootq/\/spinel\//g;
      $n =~ s/\([0-9.]*\+[0-9]* revision [0-9a-f]*\)/(revision)/g;
      $hc = md5_hex($n);
    }
    (my $o = $out) =~ s/\n+\z//;
    my $dirq = quotemeta("$dir/");
    my $on = join('', map { "$_\n" } grep { !/^Wrote / } split(/\n/, $o, -1));
    $on = "\n" if $o eq '';
    $on =~ s/$rootq/ROOT\//g;
    $on =~ s/$dirq/DIR\//g;
    my $ho = md5_hex($on);
    print { $fh->{hash} } "$path $rc $hc $ho\n";
    if (defined $csrc && (%name || @oddnames)) {
      my %seen;
      for my $w ($csrc =~ /(\w+)/ag) { $seen{$w} = 1 if $name{$w} }
      for my $odd (@oddnames) { $seen{$odd} = 1 if $csrc =~ /(?<!\w)\Q$odd\E(?!\w)/a }
      print { $fh->{named} } "$path " . join(' ', sort keys %seen) . "\n" if %seen;
    }
    unlink $c;
  } else {
    $rc = run($outf, $sp, '-c', '--no-line-map', $mode, '--method-table-check', $path, '-o', '/dev/null');
    $out = slurp($outf) // '';
  }
  # a timeout is a slow program, not evidence that the flag broke it
  my $status = 'ok';
  if ($rc != 0) {
    if ($rc != 124 && run("$dir/out2", $sp, '-c', '--no-line-map', $mode, $path, '-o', '/dev/null') == 0) {
      $status = "method-table-check-flag-exit: $rc";
    } else {
      $status = "method-table-check-exit: $rc";
    }
  }
  print { $fh->{diag} } "$path: $status\n" if $status ne 'ok';
  printf { $fh->{time} } "%s %.2f\n", $path, $cpu_sum if $times;
  for my $l (split /\n/, $out) { print { $fh->{diag} } "$path: $l\n" if $l =~ /^method-table-check:/ }
}

# the workers: each asks for a path on the shared pipe (a line shorter than
# PIPE_BUF is written whole) and is answered on its own
pipe(my $ask_r, my $ask_w) or die "pipe: $!\n";
my (%to, %pids);
for my $k (1 .. $jobs) {
  pipe(my $r, my $w) or die "pipe: $!\n";
  my $pid = fork();
  die "fork: $!\n" unless defined $pid;
  if ($pid == 0) {
    close $ask_r; close $w;
    close $_ for values %to;
    $ask_w->autoflush(1);
    my $dir = "$scratch/w$k";
    mkdir $dir or -d $dir or _exit(3);
    my %fh;
    for my $f (qw(diag hash named), $times ? ('time') : ()) { open($fh{$f}, '>', "$outdir/$f.$k") or _exit(3) }
    my $n = 0;
    while (1) {
      print $ask_w "$k\n";
      my $path = <$r>;
      last unless defined $path;
      chomp $path;
      last if $path eq '';
      one($path, $dir, \%fh);
      $n++;
    }
    for my $f (values %fh) { close $f or _exit(3) }
    open(my $cf, '>', "$outdir/count.$k") or _exit(3);
    print $cf "$n\n"; close $cf or _exit(3);
    unlink "$dir/out", "$dir/out2"; rmdir $dir;
    _exit(0);
  }
  close $r;
  $w->autoflush(1);
  $to{$k} = $w; $pids{$pid} = $k;
}
close $ask_w;
my $next = 0;
while (my $k = <$ask_r>) {
  chomp $k;
  my $w = $to{$k} or next;
  if ($next < @paths) { print $w "$paths[$next++]\n" }
  else { print $w "\n"; close $w; delete $to{$k} }
}
my $bad = 0;
while ((my $pid = wait()) > 0) { $bad = 1 if $? != 0 }
exit($bad ? 1 : 0);
