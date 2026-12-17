# The discarded builtin arm interns this file name. Its hash also appears
# in a local name below, which must not keep the file name in the pool.
class Source
  def visit
    yield "live"
  end
end

items = [Source.new, 1]
keep_fzl_76296065 = items[0]
keep_fzl_76296065.visit { |s| puts s; puts "from proc" }
