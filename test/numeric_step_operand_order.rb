def start
  p :start
  1.0
end

def limit
  p :limit
  nil
end

def stride
  p :stride
  1.0
end

start.step(limit, stride) { |x| p x; break }
start.step(limit, (p :by; 2.0)) { |x| p x; break }
start.step((p :to; 3.0), stride) { |x| p x; break }
start.step(to: limit, by: stride) { |x| p x; break }
start.step(by: stride, to: limit) { |x| p x; break }
1.step(limit, stride) { |x| p x; break }

def finite
  p :finite
  2.0
end

def no_stride
  p :stride_nil
  nil
end

begin
  start.step(finite, no_stride) { p :unexpected; break }
rescue TypeError => e
  p e.message
end
start.step(to: finite, by: no_stride) { |x| p x; break }

def invalid_limit
  p :invalid
  false
end

begin
  start.step(invalid_limit, nil) { break }
rescue TypeError => e
  p e.message
end
begin
  start.step(invalid_limit, Complex(0, 0)) { break }
rescue ArgumentError => e
  p e.message
end
