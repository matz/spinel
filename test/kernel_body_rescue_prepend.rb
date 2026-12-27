# What a Kernel body with a rescue defines and mixes in ahead of anything that may raise is Kernel's, as in a body without one.
module N
  def puts(*a) = super("n", *a)
end
module M
  def zed = :zed
end
module Late
  def late = :late
end

module Kernel
  def early = [:early, zed]
  prepend N
  include M
rescue TypeError => e
  p e
else
  FROM_ELSE = 1
ensure
  $ensured = true
end
puts "x"
p early, FROM_ELSE, $ensured

module Kernel
  begin
    include Late
    raise "stop"
  rescue => e
    p e.message
  end
end
p late

module Kernel; def third = 3 rescue 1; end
p third
