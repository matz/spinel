# A module whose own include may not run (under a condition, or in a rescue
# clause), extended into a class: its method's super reaches the included
# module's only where the include ran, as an include of the module does.
module W2
  def a = [:w, super]
end
module V4
  begin
  rescue StandardError
    include W2
  end
  def a = [:v1, super]
end
module V5
  include W2 if ARGV.empty?
  def a = [:v5, super]
end
module V6
  include W2 unless ARGV.empty?
  def a = [:v6, super]
end
class P4
  def self.a = :p
end
class K4 < P4
  def self.b = a
end
class K4
  extend V4
end
class K5 < P4
  extend V5
end
class K6 < P4
  extend V6
end
p K4.b, K5.a, K6.a
