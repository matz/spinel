# A parameter default is part of its method's frame: a default whose guard on
# the platform is followed by a read of `$~` in the same default keeps the
# match, as a read in the body does.
nil
def platform_default(a = (if RUBY_PLATFORM =~ /darwin|linux/ then $~.class else :none end))
  p a
end
platform_default
