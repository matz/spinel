# The methods of Struct and Data themselves on a Struct and a Data of the
# kernel (test/kernel/app.rb), called by a script: the walker answers them
# from the members that the kernel tells (sp_ext_record_of).

def err
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

pt = FxKernel.record_point
p pt.to_h, pt.members, pt.class.members
p pt.to_h { |k, v| [k.to_s, v] }
p pt == FxKernel.record_point, pt.eql?(FxKernel.record_point), pt != FxKernel.record_point
p pt.hash == FxKernel.record_point.hash
p pt.with(y: "w").y, pt.with(y: "w").x, pt.with.equal?(pt), pt.y
p pt.with(y: "w") == pt, pt.with(y: "w").frozen?
err { pt.with(z: 1) }
err { pt.with(1) }
p pt.respond_to?(:to_h), pt.respond_to?(:with), pt.respond_to?(:to_a), pt.class.respond_to?(:members)
case pt
in {x: [a, b], y:} then p [a, b, y]
end

pr = FxKernel.record_pair
p pr.to_h, pr.to_a, pr.deconstruct, pr.members, pr.class.members
p pr[0], pr[-1], pr[:right], pr["left"], pr.dig(:left, 1)
pr[:right] = "u"
pr[0] = [9]
p pr.to_a, pr.size, pr.values, pr.right
p pr == FxKernel.record_pair
p pr.map { |v| v.class }, pr.each { |v| p v }.equal?(pr)
pr.each_pair { |k, v| p [k, v] }
err { pr[:none] }
err { pr[2] }
p pr.respond_to?(:with), pr.respond_to?(:[])
case pr
in [l, r] then p [l, r]
end

# the member itself, whatever reader the program defines
box = FxKernel.record_box
p box.label, box.to_a, box[:label], box.to_h, box.class.members
box[:w] = 8
p box.w

price = FxKernel.record_price
p price.to_h, price.members, price == FxKernel.record_price

dot = FxKernel.record_dot
p dot.x, dot.to_h, dot.with(y: 7).to_h, dot == FxKernel.record_dot
