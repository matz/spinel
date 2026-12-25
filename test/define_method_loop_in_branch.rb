# a define_method loop in a branch of a class body defines where the branch runs
class C
  if ARGV.size == 0
    %i[a b].each { |n| define_method(n) { n } }
  else
    %i[a b].each { |n| define_method(n) { :no } }
  end
end
p C.new.a, C.new.b
class D
  if ARGV.size == 1
    %i[a b].each { |n| define_method(n) { n } }
  else
    %i[a b].each { |n| define_method(n) { :else } }
  end
end
p D.new.a
class E
  unless ARGV.empty?
    %i[x].each { |n| define_method(n) { :no } }
  end
end
p E.new.respond_to?(:x)
class F
  case ARGV.size
  when 0 then define_method(:c) { 0 }
  else define_method(:c) { 1 }
  end
  if ARGV.size == 0
    define_method(:d) { 0 }
  else
    define_method(:d) { 1 }
  end
end
p F.new.c, F.new.d
class H
  if ARGV.size == 1
    %i[g].each { |n| define_method(n) { 1 } }
  elsif ARGV.size == 0
    %i[g h].each { |n| define_method(n) { "elsif #{n}" } }
  else
    %i[g].each { |n| define_method(n) { 3 } }
  end
  case ARGV.size
  when 1
    %i[i].each { |n| define_method(n) { :one } }
  else
    %i[i].each { |n| define_method(n) { :other } }
  end
end
p H.new.g, H.new.h, H.new.i
