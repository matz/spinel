# an alias under if, of a method a begin ... ensure ... end (or a plain
# begin ... end) defines before it

class K
  begin; def t1 = 1; ensure; nil; end
  if ARGV.empty? then alias t2 t1 end
end
p K.new.t2

class L
  begin
    x = 2
    def m1 = 10
  ensure
    $ens = :ran
  end
  if ARGV.empty?
    alias m2 m1
  end
  if ARGV.size > 5
    alias m3 m1
  end
end
p L.new.m2, $ens
begin
  L.new.m3
rescue NoMethodError => e
  p e.message
end

class M
  begin; begin; def n1 = :n; end; end
  unless ARGV.size > 5 then alias n2 n1 end
end
p M.new.n2

begin; def top1 = :top; ensure; nil; end
if ARGV.empty? then alias top2 top1 end
p top2

# a private source's alias stays private
class PrivSrc
  begin
    private def m = 1
  end
  if ARGV.empty?
    alias pn m
  end
  def via_n = pn
end
p PrivSrc.new.via_n
begin
  PrivSrc.new.pn
  puts "public"
rescue NoMethodError
  puts "NoMethodError"
end

# ...and so does a superclass's private source
class PrivSup
  begin
    private def m = 2
  ensure
    nil
  end
end
class PrivSub < PrivSup
  if ARGV.empty?
    alias sn m
  end
  def via_n = sn
end
p PrivSub.new.via_n
begin
  PrivSub.new.sn
  puts "public"
rescue NoMethodError
  puts "NoMethodError"
end

