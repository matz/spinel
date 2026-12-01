# SizedQueue#push with a negative, zero or positive timeout on a closed
# SizedQueue, full and with room, on a typed and a boxed receiver.

def closed_full
  s = SizedQueue.new(1)
  s << 1
  s.close
  s
end

def closed_room
  s = SizedQueue.new(1)
  s.close
  s
end

def open_full
  s = SizedQueue.new(1)
  s << 1
  s
end

[-1, -0.5, 0, 0.0, 0r, nil, 0.01].each do |t|
  [closed_full, [closed_full, 1][0], closed_room, [closed_room, 1][0]].each do |s|
    begin
      p [t, s.push(2, timeout: t)]
    rescue => e
      p [t, e.class, e.message]
    end
  end
end

[-1, -0.5, 0, 0.01].each do |t|
  p open_full.push(2, timeout: t), [open_full, 1][0].push(2, timeout: t)
end

s = closed_full
begin
  s.push(2, timeout: -1)
rescue ClosedQueueError => e
  p e.message
end
p s.size, s.pop, s.pop
