# Kernel#system raises Errno when opening a redirect file fails (even without
# exception: true), clears $?, and closes any descriptors already opened.
require "tmpdir"

def open_fds = Dir.children("/dev/fd").size

bad = File.join(Dir.tmpdir, "spinel_no_such_dir_#{$$}", "x")
tmp = File.join(Dir.tmpdir, "spinel_sysredir_#{$$}.out")

def run_case(label, bad)
  system("true")
  before = open_fds
  begin
    r = yield
    diff = open_fds - before
    st = $? ? $?.exitstatus : nil
    puts "#{label}: ret=#{r.inspect} status=#{st.inspect} fds=#{diff}"
  rescue SystemCallError => e
    diff = open_fds - before
    st = $? ? $?.exitstatus : nil
    msg = e.message.sub(bad, "<BAD>")
    puts "#{label}: #{e.class}: #{msg} status=#{st.inspect} fds=#{diff}"
  end
end

run_case("out path", bad) { system("true", out: bad) }
run_case("in path", bad) { system("true", in: bad) }
run_case("err path", bad) { system("true", err: bad) }
run_case("out array", bad) { system("true", out: [bad, "w"]) }
run_case("fd3 path", bad) { system("true", 3 => bad) }
run_case("in+bad out", bad) { system("true", in: File::NULL, out: bad) }
run_case("out+bad err", bad) { system("true", out: File::NULL, err: bad) }
run_case("exc false", bad) { system("true", out: bad, exception: false) }
run_case("exc true", bad) { system("true", out: bad, exception: true) }
run_case("spawn out", bad) { Process.spawn("true", out: bad) }
begin
  Process.spawn("true", out: bad)
rescue Errno::ENOENT
end
p [:after_spawn_bad_cmd, system("definitely-not-a-command-xyz", out: File::NULL), $?.exitstatus]
run_case("bad chdir", bad) { system("true", chdir: bad) }
run_case("out [path,mode]", bad) { system("true", out: [tmp, "w"]) }
run_case("err :out", bad) { system("true", out: File::NULL, err: :out) }

before = open_fds
20.times do
  begin
    system("true", in: File::NULL, out: bad)
  rescue Errno::ENOENT
  end
end
p [:loop_fds, open_fds - before]

File.delete(tmp) if File.exist?(tmp)
