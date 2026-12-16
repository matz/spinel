def t(label)
  pid = yield
  Process.wait(pid) if pid.is_a?(Integer)
  puts "#{label}: ok"
rescue Exception => e
  puts "#{label}: #{e.class} #{e.message}"
end

[2**100, -2**100, 2**64, 2**63, 2**62, -2**62 - 1, 2**62 - 1, -2**62, 2**40, 2**31, -2**31 - 1].each do |v|
  t("err #{v}") { Process.spawn("true", err: v) }
  t("in #{v}") { Process.spawn("true", in: v) }
  t("key #{v}") { Process.spawn("true", v => 1) }
  t("value #{v}") { Process.spawn("true", 9 => v) }
  t("child #{v}") { Process.spawn("true", err: [:child, v]) }
  t("past child #{v}") { Process.spawn("true", 9 => [:child, v]) }
  t("group #{v}") { Process.spawn("true", [:out, :err] => v) }
  t("system #{v}") { system("true", err: v) && nil }
end
