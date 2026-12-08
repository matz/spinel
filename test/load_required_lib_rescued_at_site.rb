# A file required under a condition, in a rescue modifier's expression: a
# raise in the file, a raise statement or a call that raises, ends the
# require there and the rescue goes on, so the statements after the raise
# have not run when the statement after the require does.
if [1].size > 0
  require_relative "load_required_lib_rescued_at_site_lib/pick" rescue nil
  p Pick.new.tag
  require_relative "load_required_lib_rescued_at_site_lib/conv" rescue nil
  p Conv.new.tag
end
