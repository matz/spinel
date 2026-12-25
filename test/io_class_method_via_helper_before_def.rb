def call_it = IO.sysopen("/dev/null").class
p call_it
class IO
  def self.sysopen(*a) = :prog_sysopen
end
p call_it
