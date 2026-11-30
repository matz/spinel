groups=nil
once=true
groups=[1,2,3].slice_when do |left,right|
  if once
    once=false
    groups.rewind
  end
  true
end
p groups.next
p groups.next
p groups.next
p groups.next
