def platform_match
  if RUBY_PLATFORM =~ /darwin|linux/
  end
  $~.class
end
# A file that opens with a def: the method and the program start at the same
# offset, and the method's frame, the narrower, is the one its guard is in.
# The method reads `$~`, so its guard runs and sets it.
p platform_match
