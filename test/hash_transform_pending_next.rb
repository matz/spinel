h = {a: 1, b: 2}
result = h.transform_keys! do |key|
  begin
    next :x
  ensure
    begin
      begin
        break :stop
      ensure
        raise "canceled"
      end
    rescue
      :ignored
    end
  end
end
p result, h
