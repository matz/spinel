def with_conn
  return yield if $held
  $held = true
  begin
    result = yield
  ensure
    $held = false
  end
  result
end

def around
  yield
ensure
  $around = true
end

[1, 2].each do |i|
  v = with_conn do
    around do
      with_conn { puts i }
      nil
    end
    i > 1 ? i : "one"
  end
  p v
end
