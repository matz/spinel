require "tmpdir"

# 1. No descriptor leak on later redirect raise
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
end
r1, w1 = IO.pipe
after_fd = r1.fileno
r1.close
w1.close
p(after_fd == base_fd)

# 2. Closed and out-of-range source descriptors raise Errno::EBADF; -1 inherits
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
p [:neg1, $?.exitstatus]

# 3. EMFILE reported as Errno::EMFILE (not Errno::EBADF)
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
  p [:emfile, :ok]
rescue Errno::EMFILE
  p [:emfile, :emfile]
rescue Errno::EBADF
  p [:emfile, :ebadf]
ensure
  kept.each(&:close)
  Process.setrlimit(:NOFILE, cur_lim, max_lim)
end

# 4. NUL bytes rejected in string and [path, mode] redirects; nil/encoding modes accepted
path = File.join(Dir.tmpdir, "spinel_redir_mode_#{Process.pid}")
begin
  File.write(path, "keep")
  begin
    Process.spawn("true", out: "#{path}\0suffix")
    p [:nul_str, :accepted]
  rescue ArgumentError
    p [:nul_str, :arg_err, File.read(path)]
  end
  begin
    Process.spawn("true", out: ["#{path}\0suffix", "w"])
    p [:nul_arr, :accepted]
  rescue ArgumentError
    p [:nul_arr, :arg_err, File.read(path)]
  end
  begin
    Process.spawn("true", 3 => ["#{path}\0suffix", "w"])
    p [:nul_past_arr, :accepted]
  rescue ArgumentError
    p [:nul_past_arr, :arg_err, File.read(path)]
  end
  begin
    Process.spawn("true", 3 => [path, "w\0:UTF-8"])
    p [:nul_past_mode, :accepted]
  rescue ArgumentError
    p [:nul_past_mode, :arg_err, File.read(path)]
  end
  pid = Process.spawn("sh", "-c", "printf enc_ok", out: [path, "w:UTF-8"])
  Process.wait(pid)
  p [:enc_mode, File.read(path)]
  pid = Process.spawn("true", in: [path, nil])
  Process.wait(pid)
  p [:nil_mode, $?.exitstatus]
  pid = Process.spawn("sh", "-c", "printf fd3_enc >&3", 3 => [path, "w:UTF-8"])
  Process.wait(pid)
  p [:past_enc_mode, File.read(path)]
  pid = Process.spawn("sh", "-c", "printf fd3_extint >&3", 3 => [path, "w+:UTF-8:ASCII-8BIT"])
  Process.wait(pid)
  p [:past_extint_mode, File.read(path)]
  out_path = "#{path}_out"
  begin
    pid = Process.spawn("sh", "-c", "cat <&3", 3 => [path, nil], out: [out_path, "w:UTF-8"])
    Process.wait(pid)
    p [:past_nil_read, File.read(out_path)]
  ensure
    File.delete(out_path) if File.exist?(out_path)
  end
  missing = "#{path}_missing"
  begin
    Process.spawn("true", 3 => [missing, nil])
    p [:past_nil_missing, :accepted]
  rescue Errno::ENOENT
    p [:past_nil_missing, :enoent]
  end
  begin
    Process.spawn("true", 3 => [path, "z:UTF-8"])
    p [:past_bad_mode, :accepted]
  rescue ArgumentError
    p [:past_bad_mode, :arg_err]
  end
ensure
  File.delete(path) if File.exist?(path)
end
