# Dead undef or alias with an interpolated symbol name in a reopened core
# class does not disable RUBY_ENGINE guard folding in the prescan.
if false
  class String
    undef :"#{"foo"}"
  end
end

class String
  if false
    alias :"#{"=="}" :eql?
  end
end

if RUBY_ENGINE == "jruby"
  require_relative "require_unreachable/syntax_error"
end

puts "ok"
