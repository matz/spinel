# Builtin methods with a block on an instance of a subclass of Array, Hash or String
class SS < String; end
class HH < Hash; end
class SC < Array; end
s=SC.new([[1,2],[1,3],[2,1]])
%i[uniq! uniq sort_by! sort_by map! select! reject! keep_if delete_if collect! each_index rindex find detect index find_index sum count partition group_by min_by max_by reduce take_while drop_while any? all? none? flat_map bsearch permutation sum each_entry reverse_each chunk_while slice_when filter_map sort! sort min max minmax inject].each do |m|
  d=s.dup
  r = begin d.send(m){|*x| nil} rescue $!.class end
  r = r.to_a if Enumerator===r
  p [m, r, r.class, d]
end
h=HH.new; h[1]=2; h[3]=4
%i[select reject map each_pair transform_values transform_keys delete_if keep_if reject! select! filter_map min_by sort_by sum any? all? count find group_by partition to_h each_key each_value merge! update fetch].each do |m|
  d=h.dup
  r = begin m==:to_h ? d.to_h{|a,b|[b,a]} : m.to_s=~/merge|update/ ? d.send(m,{1=>7}){|k,a,b| a+b} : m==:fetch ? d.fetch(9){8} : d.send(m){|*x| nil} rescue $!.class end
  p [m, r, r.class, d]
end
t=SS.new("abc def")
%i[each_char each_line each_byte upto scan gsub sub gsub! sub! tr each_grapheme_cluster].each do |m|
  d=t.dup
  r = begin %i[scan gsub sub gsub! sub!].include?(m) ? d.send(m,/[a-c]/){|x| "-"} : m==:upto ? d.upto("abc deg"){|x|x} : m==:tr ? d.tr("a","b") : d.send(m){|x| x} rescue $!.class end
  p [m,r,r.class,d]
end
class SC < Array
  def initialize(a); super(); a.each{|x| self << x}; end
  def n; uniq!{|x| x[0]}; end
end
s=SC.new([[1,2],[1,3],[2,1]]); s.n; p s, s.class
s=SC.new([[1,2],[1,3],[2,1]])
p s.uniq{|x|x[0]}, s.sort_by!{|x| -x[1]}, s.sort!{|a,b| a<=>b}
s=SC.new([3,1]); s.map!{|x|x+1}; s.select!{|x|x>2}; s.reject!{|x| x>9};s.delete_if{|x|x>9}; p s; p s.collect!{|x|x}
class Child < SC; end
data = Child.new([1, 2, 1])
p data.uniq! { |n| n }.equal?(data), data
class Override < SC
  def uniq! = :own
end
p Override.new([]).uniq! { raise }
