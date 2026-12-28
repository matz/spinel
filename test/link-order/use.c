/* an object that calls into libdemo.a (link-order-test) */
int sp_link_order_demo(int x);
int sp_link_order_use(int x) { return sp_link_order_demo(x) + 1; }
