def live
  Time.stamp.class
end
class << Time
  alias stamp now unless ARGV.empty?
  alias stamp now
end
p live
