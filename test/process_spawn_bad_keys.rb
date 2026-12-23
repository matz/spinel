# A redirect key that names nothing, or a redirect with no action, raises as CRuby's spawn and system do
def e = (yield rescue "#{$!.class} #{$!.message}")
n = ->(x) { ARGV.empty? ? x : 0 }
p e { system("true", n[1] => nil) }, e { system("true", n[nil] => 1) }
p e { system("true", n[1.5] => 1) }, e { system("true", n["out"] => 1) }
p e { system("true", n[:out] => nil) }, e { system("true", n[5] => nil) }
p e { system("true", n[:pgroup] => nil) }
p e { spawn("true", n[1] => nil) }, e { spawn("true", n[nil] => 1) }
p e { system("true", nil => 1) }, e { system("true", 1 => nil) }, e { system("true", out: nil) }

# a value that does not convert is reported ahead of a descriptor that is not open
def two_faults = (yield rescue "#{$!.class} #{$!.message}")
p two_faults { system("true", err: 77, out: 2**31) }
p two_faults { system("true", out: 2**31, err: 77) }
p two_faults { spawn("true", err: 77, out: 2**31) }
p two_faults { system("true", out: [:child, 0], err: 2**31) }
p two_faults { spawn("true", {1 => 2**70, "out" => "/dev/null"}) }
