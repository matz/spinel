# A module two includes of each module bring, each under the same run-time
# conditions further down: its guard in each module joins the conditions
# once, however many ways reach them.
module Seen; end
module Unseen; end
module A0; include Seen if ARGV.size == 0; end
module B0; include Unseen if ARGV.size > 5; end
module A1; include A0; include B0; include Unseen if ARGV.size > 6; end
module B1; include A0; include B0; include Unseen if ARGV.size > 7; end
module A2; include A1; include B1; include Unseen if ARGV.size > 8; end
module B2; include A1; include B1; end
module A3; include A2; include B2; end
module B3; include A2; include B2; include Seen if ARGV.size > 9; end
class Top; include A3; include B3; end
p Top.ancestors
p Top.include?(Seen), Top.include?(Unseen), Top.new.is_a?(Seen), Top.new.is_a?(Unseen)
p A2 <= Seen, B3 <= Seen, B0 <= Seen, A3 <= Unseen, B2.include?(Unseen)
p B3.ancestors.size, A1.ancestors
