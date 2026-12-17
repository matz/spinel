# Process.spawn's last argument in a value that may hold another type is
# the options only where it is a Hash when it runs; a String is an argument.
c = ["echo hi", 2.5][0]
Process.wait(Process.spawn("sh", "-c", c))
Process.wait(Process.spawn("sh", "-c", "echo ok"))
e = [{ "SPX" => "env" }, 1][0]
Process.wait(Process.spawn(e, ["echo $SPX", 1][0]))
Process.wait(Process.spawn(e, "sh", "-c", ["echo $SPX two", 1][0]))
a = [["sh", "-c"], 1][0]
Process.wait(Process.spawn(*a, ["echo splat", 1][0]))
STDOUT.flush
begin
  Process.spawn("sh", "-c", [nil, 1][0])
rescue TypeError => x
  p x.class
end
