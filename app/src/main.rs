use rune::{AppSpec, Cx, El, col, text};

#[derive(Default)]
struct State;

fn view(_: &State, cx: &mut Cx<State>) -> El {
    let k = rune_kit::Kit::neutral(cx.system_dark());
    col().w_full().h_full().center().fill(k.c.bg_base).child(text("GrandOrgue").font(k.ty.body_medium).color(k.c.text_base))
}

fn main() {
    rune::run(AppSpec::new("GrandOrgue", (800.0, 600.0), State::default, view));
}
