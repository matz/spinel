# An object that is in $LOAD_PATH more than once: each place keeps the path that
# its to_path gave for it, also after the list is changed
class Turns
  def initialize = @n = 0
  def to_path = "/nodir/#{@n += 1}"
end
k = FxKernel::Paths.new
turns = Turns.new
# the order of the paths, with the numbers replaced by their ranks
ranks = -> { l = k.list; n = l.grep(/\d/).map(&:to_i).sort; l.map { |x| x =~ /\d/ ? n.index(x.to_i) + 1 : x } }
$LOAD_PATH.replace([turns, turns])
p ranks.()
$LOAD_PATH.unshift("/nodir/base")
p ranks.()
$LOAD_PATH << turns
p ranks.()
$LOAD_PATH.insert(1, "/nodir/more")
p ranks.()
$LOAD_PATH.shift
$LOAD_PATH.delete_at(1)
p ranks.()
$LOAD_PATH.push("/nodir/end", turns)
p ranks.()
begin
  require "nofile_of_any_name"
rescue LoadError => e
  puts e.message
end
$LOAD_PATH.unshift("/nodir/first")
p ranks.()
