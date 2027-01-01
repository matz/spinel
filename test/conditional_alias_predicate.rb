def on? = ARGV.size > 5

class Off
  def source = :source
  alias pick source
  alias saved pick if on?
end
p Off.new.pick

class Local
  def self.on = false
  def source = :local
  alias pick source
  alias saved pick if on
end
p Local.new.pick

class On
  def source = :saved
  alias pick source
  alias saved pick unless on?
end
p On.new.saved
