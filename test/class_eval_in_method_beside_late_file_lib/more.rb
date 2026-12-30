module Engine
  def self.extra = "extra"
  begin
    send(:remove_const, :Absent)
  rescue NameError
    puts "no such constant"
  end
end
class Part
  def extra = "part extra"
end
