# `x ||= exit(...)` gives no value either, so the parameter keeps the type its callers pass.
def quit(x) = (x ||= exit(3); x)
p quit(1)
begin
  quit(nil)
rescue SystemExit => e
  p e.status
end
