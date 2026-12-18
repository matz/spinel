# A block return that leaves a yielding method spliced inside an ensure, and
# reaches the top level through a second splice of the same method, has no
# value slot to convert into there.

def with_conn
  unless $c.nil?
    result = yield
    return result
  end
  $c = 1
  begin
    result = yield
  ensure
    $c = nil
  end
  result
end

def connected_to
  result = nil
  begin
    with_conn do
      result = yield
      nil
    end
  ensure
    nil
  end
  result
end

connected_to do
  with_conn do
    connected_to do
      with_conn do
        raise "bad" unless $c
      end
    end
  end
end
puts "done"
