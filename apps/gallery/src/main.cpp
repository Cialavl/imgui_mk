import std;
import mkui_gallery;

int main(int argc, char** argv) {
	return gallery::run(argc > 1 && std::string_view(argv[1]) == "--smoke");
}
