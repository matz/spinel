# spinel: int64
# A trap handler runs at a poll -- a loop's back edge -- between a loop's
# test of i against a.size and its read of a[i], and can shrink a: the reads
# past the new end answer nil, in `a.size.times { |i| }` and in
# `m = a.size; while i < m` alike. The second pass spins until the handler
# has run, which a child process sends half a second after the loop starts.
$stdout.sync = true

def kick(sig)
  Process.spawn("sh", "-c", "sleep 0.5; kill -#{sig} #{Process.pid}")
end

def times_trap(a)
  trap("USR1") { a.pop(2) }
  pid = kick("USR1")
  nils = 0
  a.size.times do |i|
    k = 0 if i == 1
    k += 1 while k && a.size == 4 && k < 50_000_000_000
    x = a[i]
    nils += 1 if x.nil?
  end
  Process.wait(pid)
  [nils, a.size]
end

def while_trap(a)
  trap("USR2") { a.pop(2) }
  pid = kick("USR2")
  nils = 0
  m = a.size
  i = 0
  k = nil
  while i < m
    k = 0 if i == 1
    k += 1 while k && a.size == 4 && k < 50_000_000_000
    x = a[i]
    nils += 1 if x.nil?
    i += 1
  end
  Process.wait(pid)
  [nils, a.size]
end

p times_trap([1, 2, 3, 4])
p while_trap([1, 2, 3, 4])
