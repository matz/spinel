require "stringio"
# a second super would open what was closed since the first
class N < StringIO
  def initialize_dup(o); super; close_read; super; end
end
p N.new(+"a").dup.closed_read?
