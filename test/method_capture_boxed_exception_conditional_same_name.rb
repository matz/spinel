# `method` on a rescued program exception whose class defines the name under a condition, where an unrelated class
# defines the same name: the def's cell still says whether it ran.
class E < StandardError
  if ARGV.size < 9
    def key = :mine
  end
  if ARGV.size > 9
    def gone = :no
  end
  if ARGV.size < 9
    private def hidden = :hidden
  end
end
class F < E; end
class Other
  def key = 1
  def gone = 2
  def hidden = 3
end
p Other.new.key, Other.new.gone, Other.new.hidden

def show(ex)
  raise ex
rescue StandardError => e
  begin
    p e.method(:key).call
  rescue NameError => x
    puts x.class, x.message
  end
  begin
    p e.method(:gone).call
  rescue NameError => x
    puts x.class, x.message
  end
  begin
    p e.method(:hidden).call
  rescue NameError => x
    puts x.class, x.message
  end
end
show(E)
show(F)
show(RuntimeError)
