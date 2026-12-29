# frozen_string_literal: true
require "tmpdir"

$stdout.sync = true

# 1. Symbol and integer standard redirects in Fluxpinel match CRuby
Dir.mktmpdir do |dir|
  path = File.join(dir, "out.txt")
  sh = ["sh", "-c", "echo o; echo e >&2"]

  pid = Process.spawn(*sh, err: :out, out: path)
  Process.wait(pid)
  p sym_err_out: File.read(path)

  pid = Process.spawn(*sh, err: 1, out: path)
  Process.wait(pid)
  p int_err_1: File.read(path)

  pid = Process.spawn(*sh, err: [:child, :out], out: path)
  Process.wait(pid)
  p child_err_out: File.read(path)

  pid = Process.spawn("sh", "-c", "echo a1", out: [path, "w"])
  Process.wait(pid)
  pid = Process.spawn("sh", "-c", "echo a2", out: [path, "a"])
  Process.wait(pid)
  p arr_append: File.read(path)

  # IO sources 0..2 are duplicated so out: [path, "w"], err: $stdout sends stderr
  # to parent stdout instead of path.
  r_out, w_out = IO.pipe
  saved_out = $stdout.dup
  begin
    $stdout.reopen(w_out)
    pid = Process.spawn("sh", "-c", "printf file_part; printf std_part >&2",
                        out: [path, "w"], err: $stdout)
    Process.wait(pid)
  ensure
    $stdout.reopen(saved_out)
    saved_out.close
    w_out.close
  end
  captured_out = r_out.read
  r_out.close
  p io_std_dup: [File.read(path), captured_out]

  # Embedded NUL in string or array redirect path raises ArgumentError without
  # modifying the prefix file.
  File.write(path, "keep")
  nul_arr = begin
    Process.spawn("true", out: ["#{path}\0suffix", "w"])
    :accepted
  rescue ArgumentError
    :arg_err
  end
  nul_str = begin
    Process.spawn("true", out: "#{path}\0suffix")
    :accepted
  rescue ArgumentError
    :arg_err
  end
  nul_past_arr = begin
    Process.spawn("true", 3 => ["#{path}\0suffix", "w"])
    :accepted
  rescue ArgumentError
    :arg_err
  end
  nul_past_str = begin
    Process.spawn("true", 3 => "#{path}\0suffix")
    :accepted
  rescue ArgumentError
    :arg_err
  end
  nul_past_mode = begin
    Process.spawn("true", 3 => [path, "w\0:UTF-8"])
    :accepted
  rescue ArgumentError
    :arg_err
  end
  p nul_paths: [nul_arr, nul_str, nul_past_arr, nul_past_str, nul_past_mode, File.read(path)]

  big_fd = begin
    Process.spawn("true", out: (1 << 40))
    :accepted
  rescue RangeError
    :range_err
  rescue Errno::EBADF
    :ebadf
  end
  p big_fd_range: big_fd

  # nil and encoding-suffixed modes in [path, mode] redirects.
  pid = Process.spawn("sh", "-c", "printf enc_ok", out: [path, "w:UTF-8"])
  Process.wait(pid)
  p enc_mode: File.read(path)
  pid = Process.spawn("sh", "-c", "cat", in: [path, nil], out: [File.join(dir, "copy.txt"), "w+:UTF-8"])
  Process.wait(pid)
  p nil_mode: File.read(File.join(dir, "copy.txt"))
  bad_mode = begin
    Process.spawn("true", out: [path, "z:UTF-8"])
    :accepted
  rescue ArgumentError
    :arg_err
  end
  p bad_enc_mode: bad_mode

  # Past-standard descriptor [path, mode] redirects with nil and encoding modes.
  pid = Process.spawn("sh", "-c", "printf fd3_enc >&3", 3 => [path, "w:UTF-8"])
  Process.wait(pid)
  p past_enc_mode: File.read(path)
  pid = Process.spawn("sh", "-c", "printf fd3_extint >&3", 3 => [path, "w+:UTF-8:ASCII-8BIT"])
  Process.wait(pid)
  p past_extint_mode: File.read(path)
  copy3 = File.join(dir, "copy3.txt")
  pid = Process.spawn("sh", "-c", "cat <&3", 3 => [path, nil], out: [copy3, "w:UTF-8"])
  Process.wait(pid)
  p past_nil_read: File.read(copy3)
  past_nil_missing = begin
    Process.spawn("true", 3 => [File.join(dir, "missing.txt"), nil])
    :accepted
  rescue Errno::ENOENT
    :enoent
  end
  p past_nil_missing: past_nil_missing
  past_bad_mode = begin
    Process.spawn("true", 3 => [path, "z:UTF-8"])
    :accepted
  rescue ArgumentError
    :arg_err
  end
  p past_bad_mode: past_bad_mode
end

# 2. No descriptor leak on later raise (closed IO, bad symbol, bad past-std)
r0, w0 = IO.pipe
base_fd = r0.fileno
r0.close
w0.close

closed_r, closed_w = IO.pipe
closed_fd = closed_r.fileno
closed_r.close

10.times do
  begin
    Process.spawn("true", out: :out, err: :bogus)
  rescue ArgumentError
  end
  begin
    Process.spawn("true", out: "/dev/null", err: closed_r)
  rescue IOError
  end
  begin
    Process.spawn("true", out: "/dev/null", 3 => [1, 2])
  rescue TypeError
  end
end
r1, w1 = IO.pipe
after_fd = r1.fileno
r1.close
w1.close
p no_fd_leak: (after_fd == base_fd)

# 3. Closed and out-of-range source descriptors raise Errno::EBADF; -1 inherits
[closed_fd, -2, -5, -100, 0x7fffffff].each do |fd|
  begin
    pid = Process.spawn("true", out: fd)
    Process.wait(pid)
    p [fd == closed_fd ? :closed : fd, :accepted]
  rescue Errno::EBADF
    p [fd == closed_fd ? :closed : fd, :ebadf]
  end
end
closed_w.close

pid = Process.spawn("true", out: -1)
Process.wait(pid)
p neg1_status: $?.exitstatus

# 4. EMFILE reported as Errno::EMFILE (not Errno::EBADF)
cur_lim, max_lim = Process.getrlimit(:NOFILE)
kept = []
begin
  target = [base_fd + 4, cur_lim].min
  Process.setrlimit(:NOFILE, target, max_lim)
  loop do
    kept << File.open("/dev/null", "r")
  end
rescue Errno::EMFILE
end
begin
  pid = Process.spawn("true", err: :out)
  Process.wait(pid)
  p emfile_check: :ok
rescue Errno::EMFILE
  p emfile_check: :emfile
rescue Errno::EBADF
  p emfile_check: :ebadf
ensure
  kept.each(&:close)
  Process.setrlimit(:NOFILE, cur_lim, max_lim)
end

# 5. Repeated past-std sources cannot push a closed standard source out of
# validation / named exclusion.
r_src, w_src = IO.pipe
c_r, c_w = IO.pipe
c_fd = c_r.fileno
c_r.close
many_opts = { out: 1, err: c_fd }
(10..45).each { |d| many_opts[d] = r_src.fileno }
res_many = begin
  pid = Process.spawn("true", **many_opts)
  Process.wait(pid)
  :accepted
rescue Errno::EBADF
  :ebadf
end
r_src.close
w_src.close
c_w.close
p repeated_named_ebadf: res_many
