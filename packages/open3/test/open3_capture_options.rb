# The options of spawn that the capture methods pass on
require "open3"

ENV["OPEN3_PARENT"] = "1"
out, status = Open3.capture2e({ "A" => "1" }, "/usr/bin/env", unsetenv_others: true)
p out, status.success?
p Open3.capture2({ "A" => "2" }, "/usr/bin/env", unsetenv_others: true)[0]
p Open3.capture3({ "A" => "3" }, "/usr/bin/env", unsetenv_others: true).first(2)
p Open3.capture2e("env", unsetenv_others: false)[0].include?("OPEN3_PARENT=1")
p Open3.capture2e("pwd; cat", chdir: "/", stdin_data: "in\n")[0]
p Open3.capture3("echo a; echo b >&2", binmode: true).first(2)
Open3.popen2e({ "A" => "4" }, "/usr/bin/env", unsetenv_others: true) { |i, o, _| i.close; p o.read }

# a key that is no option of spawn
def refused = (yield; "taken") rescue "#{$!.class}: #{$!.message}"
puts refused { Open3.capture2("echo hi", stdin_dat: "x") }
puts refused { Open3.capture2e("echo hi", unsetenv_other: true) }
puts refused { Open3.capture3("echo hi", bogus: 1) }
puts refused { Open3.popen2("echo hi", bogus: 1) { 1 } }
puts refused { Open3.popen2e("echo hi", bogus: 1) { 1 } }
puts refused { Open3.popen3("echo hi", stdin_data: "k") { 1 } }
puts refused { Open3.capture2("echo hi", pgroup: true, close_others: true) }
