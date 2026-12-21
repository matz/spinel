# A tap or then on a call that never returns, as one branch of a method's
# value whose other branch is an Array.
def ntv_stop = throw(:done)
def ntv_run = ARGV.empty? ? ntv_stop.tap { } : [1]
def ntv_then = ARGV.empty? ? ntv_stop.then { |v| v } : "s"
catch(:done) { p ntv_run }
puts "ok"
catch(:done) { p ntv_then }
puts "ok2"
class NtvShape
  def run = ARGV.empty? ? area.tap { } : [1]
end
class NtvCircle < NtvShape
  def area = throw(:done)
end
catch(:done) { p NtvCircle.new.run }
puts "ok3"
