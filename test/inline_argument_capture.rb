def nested_match(arg)
  yield
  p $1
end
nested_match(nested_match((x = /(leaf)/ =~ "leaf"; x = nil if ARGV.size > 99; x)) { p $1 }) { p $1 }
def capture_arg(value)
  p value
  yield
  p $1
end
/(caller)/ =~ "caller"
capture_arg($1) { p $1 }
capture_arg(Regexp.last_match(1)) { p $1 }
