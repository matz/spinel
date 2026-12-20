# A return from an inlined yielding method exits that method after
# closing the Enumerator or completing the Array filter. The caller
# still runs the rest of its protected body before its own ensure.
def first_match(items)
  e = items.each
  e.each { |item| return :found if item == 2 }
  yield
end

def remove_until(items)
  items.reject! do |item|
    return "stopped" if item == 3
    item.odd?
  end
  yield
end

items = [1, 2, 3, 4]
begin
  p first_match(items) { :miss }
  p remove_until(items) { "miss" }
  p items
ensure
  p :cleanup
end
p :done

# A block spliced through two yielding methods returns to its own caller.
def reject_items(items)
  items.reject! { |x| return :done if x == 3; yield x; x.odd? }
  :tail
end

def reject_from_middle(items)
  p reject_items(items) { |x| return :early if x == 3; yield x }
  :done
ensure
  p :middle
end

def invoke(items)
  reject_from_middle(items) { |x| return 99 if x == 2 }
  :done
ensure
  p :outer
end
values = [1, 2, 3]
p invoke(values)
p values
