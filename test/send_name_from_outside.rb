# A send whose name comes from outside the program's text (ARGV, a line cut
# into words) reaches every method of the receiver. Read out of ARGV, handed
# to a block or taken by a multiple assignment, the name counted as one of
# the program's literals, and the send raised NoMethodError for a method that
# exists.
class App
  attr_accessor :size
  def start = puts("started")
  def stop = puts("stopped")
  def add(x) = puts("add #{x}")
  private def hidden = puts("hidden")
end
app = App.new

# --- ARGV
app.send(ARGV[0])
app.send(ARGV.first)
app.public_send(ARGV.last)
ARGV.each { |cmd| app.send(cmd) }
ARGV.each { app.send(_1) }
ARGV.map(&:to_sym).each { app.send(it) }
ARGV.each_with_index { |cmd, i| print i, " "; app.send(cmd) }
for cmd in ARGV do app.send(cmd) end
one, two = ARGV
app.send(one)
app.send(two)
head, *tail = ARGV
app.send(head)
tail.each { |t| app.send(t) }
case ARGV
in [c, *]
  app.send(c)
end
def run(app, name, *args) = app.send(name, *args)
run(app, *ARGV.first(1))
run(app, *"add 5".split)
name, *args = "add 6".split
app.send(name, *args)
opts = { cmd: ARGV[1] }
app.send(opts[:cmd])
opts[:cmd] = ARGV.dup.shift
app.send(opts[:cmd])

# --- the words of a String
"start stop".split.each { |w| app.send(w) }
"add 1;add 2".split(";").each { |l| name, x = l.split; app.send(name, x) }
"start,stop".scan(/\w+/) { |w| app.send(w) }
"stop\nstart\n".each_line(chomp: true) { |l| app.send(l) }
"start\n".chomp.then { |w| app.send(w) }
