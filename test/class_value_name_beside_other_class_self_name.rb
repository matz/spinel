# A class of the program defining its own `self.name` leaves `name` on a
# Class value that cannot hold that class answering Module#name.
class Named
  def self.name = "named"
end
class AppError < StandardError; end

k = AppError
k = nil if ARGV.size > 99
p k.name

s = String
s = nil if ARGV.size > 99
p s.name

def pick(v) = v
p pick([AppError, 1][0]).name

# a value that can be the class keeps its own method
n = Named
n = nil if ARGV.size > 99
p n.name

[Named, AppError, Integer].each { |c| p c.name }
