# `$~ ||= v` reads the match state, so the frame's platform regexp guard
# would run for it; the write itself is not compiled yet.
if RUBY_PLATFORM =~ /darwin|linux/
end
m = ($~ ||= nil)
p m.class
