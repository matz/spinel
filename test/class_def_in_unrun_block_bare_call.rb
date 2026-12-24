# A def in a class body's block that never runs replaces nothing: a bare
# call of the name in another method, or anywhere in the program, still
# finds the def written ahead of the block.
class T
  def initialize
    @log = ""
  end
  def run
    @log = @log + "o"
  end
  ARGV.each { def run = Integer }
  def report
    run
    "log=" + @log
  end
end
puts T.new.report
p T.new.run

class U
  def run = 1
  ARGV.each { |a| def run = 2 }
end
class U
  def go = run
end
p U.new.go, U.new.run
def top_call = run rescue nil

class V
  def run = 1
  [1].each { def run = 2 }
  def go = run
end
p V.new.go
