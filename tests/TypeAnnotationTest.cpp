#include <Models/ApplicationModel.h>
#include <AppGlobal.h>
#include <Actions/Actions.h>
#include <Controls/MenuControl.h>
#include <Controls/MeActionsControl.h>
#include <Me/include/MeParser.h>
#include <Me/include/MeContainer.h>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QQuickView>
#include <QQuickItem>
#include <QSettings>
#include <QTemporaryDir>
#include <iostream>

namespace
{
	void check(bool ok, const char* message)
	{
		if (!ok) throw std::runtime_error(message);
	}

	void write(const QString& path, const QByteArray& data)
	{
		QFile file(path);
		check(file.open(QIODevice::WriteOnly) && file.write(data) == data.size(), "Fixture write failed");
	}

	QQuickItem* findItem(QQuickItem* item, const QString& text)
	{
		if (item->property("text").toString() == text) return item;
		for (auto* child : item->childItems())
			if (auto* match = findItem(child, text)) return match;
		return nullptr;
	}

	void openMenu(QQuickView& view)
	{
		view.setSource(QUrl("qrc:/qt/qml/com/Application/ActionsList.qml"));
		auto* root = view.rootObject();
		check(root && QMetaObject::invokeMethod(root, "open"), "Cannot open the QML actions list");
		view.show();
		QCoreApplication::processEvents();
	}

	MeFormulaRes* lookup(MeActionsModel& menu, const QString& path, const QString& name)
	{
		for (auto* section : menu.sections())
			if (section->name() == path)
				for (auto* action : section->actions())
					if (action->name() == name) return qobject_cast<MeFormulaRes*>(action);
		return nullptr;
	}
}

int main(int argc, char** argv)
try
{
	QGuiApplication app(argc, argv);
	QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
	QTemporaryDir project;
	check(project.isValid(), "Missing test project");
	QCoreApplication::setOrganizationName("TryAlgebraTests");
	QSettings::setDefaultFormat(QSettings::IniFormat);
	QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, project.path());
	ApplicationModel model;
	AppGlobal::appMod = &model;
	model.setCurrentFolder(project.path());
	MenuControl menu;
	MeActionsControl control;
	auto* docs = model.docModel();

	QDir sample(QFileInfo(QString::fromUtf8(__FILE__)).absolutePath() + "/../examples");
	QDir copy(project.path());
	check(copy.mkpath("lib"), "Cannot create example project");
	for (auto path : {"Calculus.mdoc", "Derivatives.mdoc", "Integrals.mdoc", "Trigonometry.mdoc",
		"lib/Functions.mdoc", "lib/Matching.mdoc"})
		check(QFile::copy(sample.filePath(path), copy.filePath(path)), "Missing example file");

	// The example project has one functions file. Add a second grammar only
	// to the test copy to exercise the debug chooser and changing local types.
	write(copy.filePath("lib/Vectors.mdoc"), R"($Functions
\tp\{Vec \vr\uni\{n\}\,\vr\uni\{x\}\}+\tp\{Vec \vr\uni\{n\}\,\vr\uni\{y\}\} : Vec \vr\uni\{n\} vectorAdd 30
)");
	write(copy.filePath("lib/Direct.mdoc"), "$Trs\n");
	write(copy.filePath("DirectOnly.mdoc"), R"($Formulas
$ImportParser
lib/Functions.mdoc
$ImportTrs
lib/Direct.mdoc
$$Direct
\fr\{d\,dx\}(\tp\{Real\,x\}\sup\{\tp\{Real\,2\}\})=\tp\{Real\,2\}*\tp\{Real\,x\}
$$Ground
\tp\{Real\,0\}+\tp\{Real\,1\}=\tp\{Real\,1\}
$$Zero factors
\tp\{Real\,0\}*\tp\{Real\,\vr\uni\{x\}\}=\tp\{Real\,0\}=\tp\{Real\,\vr\uni\{y\}\}*\tp\{Real\,0\}
$$Literal x
\tp\{Real\,\vr\uni\{x\}\}+\tp\{Real\,x\}=\tp\{Real\,x\}+\tp\{Real\,\vr\uni\{x\}\}
)");
	auto error = menu.compile();
	if (!error.isEmpty()) throw std::runtime_error(error.toStdString());
	// No working document was open at compile time. No imports are required.
	Actions::openDocument(QUrl::fromLocalFile(copy.filePath("Calculus.mdoc")));
	auto* doc = docs->currDoc()->meDoc();
	doc->type(L"a+b*c", true);
	const auto original = doc->getText();
	MeActionsModel actions;
	actions.update();
	check(actions.functionFiles() == QStringList{"lib/Functions.mdoc", "lib/Vectors.mdoc"}, "Parser choices");
	check(!control.annotateTypes("lib/Vectors.mdoc") && doc->getText() == original, "Wrong parser succeeded");
	{
		QQuickView view;
		openMenu(view);
		auto* button = findItem(view.rootObject(), "Annotate expression with types");
		check(button && !findItem(view.rootObject(), "lib/Functions.mdoc"), "Expected collapsed dropdown");
		check(QMetaObject::invokeMethod(button, "click"), "Cannot open dropdown");
		QCoreApplication::processEvents();
		auto* real = findItem(view.rootObject(), "lib/Functions.mdoc");
		check(real && findItem(view.rootObject(), "lib/Vectors.mdoc"), "Missing QML choices");
		check(QMetaObject::invokeMethod(real, "click") && !view.rootObject()->isVisible(), "Debug action failed");
	}
	const std::wstring expected = LR"(\tp\{Real\,\trm\2\{add\,\tp\{Real\,a\}\,\tp\{Real\,\trm\2\{multiply\,\tp\{Real\,b\}\,\tp\{Real\,c\}\}\}\}\})";
	check(doc->getSelectedText() == expected, "Wrong debug replacement");
	doc->undo();
	check(doc->getText() == original, "Annotation undo failed");

	auto select = [&](const std::wstring& expression, std::wstring declarations =
		L"a : Real\nb : Real\nc : Real\nx : Real\n0 : Real\n1 : Real\n2 : Real\n3 : Real") {
		doc->selectAll();
		doc->type(std::move(declarations) + L"\n");
		doc->type(expression, true);
		actions.update();
	};
	auto requireFormula = [&](const QString& file, const QString& name) {
		auto* result = lookup(actions, file, name);
		if (!result) throw std::runtime_error("Missing formula " + name.toStdString());
		return result;
	};
	auto derivative = [&](const QString& name) { return requireFormula("Derivatives.mdoc", name); };
	auto integral = [&](const QString& name) { return requireFormula("Integrals.mdoc", name); };
	auto trig = [&](const QString& name) { return requireFormula("Trigonometry.mdoc", name); };
	auto definite = [](std::wstring lower, std::wstring upper, std::wstring body) {
		return L"\\ft\\\u222b\\{" + upper + L"\\," + lower + L"\\}" + body + L" dx";
	};

	auto simplify = [&] { return control.simplify("lib/Functions.mdoc", "lib/Matching.mdoc"); };
	select(L"sin(0+x)*(1*cos(a))");
	check(actions.simplifiers().size() == 1, "Duplicate or empty TRS in menu");
	const auto unsimplified = doc->getText();
	{
		QQuickView view;
		openMenu(view);
		auto* button = findItem(view.rootObject(), "Simplify");
		check(button && QMetaObject::invokeMethod(button, "click") && !view.rootObject()->isVisible(),
			"Cannot simplify from the actions menu");
	}
	check(doc->getSelectedText() == L"sin(x)*cos(a)", "Did not extract both smaller subterms");
	doc->undo();
	check(doc->getText() == unsimplified, "Simplification was not a single undo step");
	select(L"sin(x)*sin(x)");
	check(simplify().isEmpty() && doc->getSelectedText() == LR"(sin(x)\sup\{2\})", "Repeated subtree cost");
	select(LR"(\fr\{d\,dx\}(\fr\{1*sin(x+0)\,1\}))");
	check(simplify().isEmpty() && doc->getSelectedText() == LR"(\fr\{d\,dx\}(sin(x)))", "Nested fractions");
	select(definite(L"0", L"b", L"sin(x+0)"));
	check(simplify().isEmpty() && doc->getSelectedText() == L"\\ft\\\u222b\\{b\\,0\\}sin(x)dx", "Simplifying a bound term");
	select(L"(a + x)");
	check(!simplify().isEmpty() && doc->getSelectedText() == L"(a + x)", "Equal cost changed the selection");
	{
		QQuickView view;
		openMenu(view);
		auto* button = findItem(view.rootObject(), "Simplify");
		check(button && QMetaObject::invokeMethod(button, "click"), "Cannot simplify an irreducible expression");
		QCoreApplication::processEvents();
		check(view.rootObject()->isVisible() && doc->getSelectedText() == L"(a + x)",
			"An equal-cost result closed the menu or replaced the selection");
	}
	select(L"x*x");
	check(!simplify().isEmpty() && doc->getSelectedText() == L"x*x", "Equal cost square changed the selection");
	select(L"a+0", L"a : Vec 2\n0 : Real");
	check(!simplify().isEmpty() && doc->getSelectedText() == L"a+0", "Ill-typed selection changed");

	select(LR"(\fr\{d\,dx\}(sin(x\sup\{2\})))");
	check(derivative("Sine chain rule")->partsNum() == 2, "Missing direct match");
	{
		QQuickView view;
		openMenu(view);
		auto* name = findItem(view.rootObject(), "Sine chain rule");
		check(name && findItem(view.rootObject(), "Derivatives.mdoc"), "Missing QML formula group");
		auto* prev = findItem(name->parentItem(), QStringLiteral("\u25c0"));
		auto* next = findItem(name->parentItem(), QStringLiteral("\u25b6"));
		const auto expanded = LR"(cos(x\sup\{2\})*\fr\{d\,dx\}(x\sup\{2\}))";
		check(QMetaObject::invokeMethod(name, "click") && doc->getSelectedText() == expanded, "Compound substitution");
		check(prev && QMetaObject::invokeMethod(prev, "click") &&
			doc->getSelectedText() == LR"(\fr\{d\,dx\}(sin(x\sup\{2\})))", "Previous form");
		check(next && QMetaObject::invokeMethod(next, "click") && doc->getSelectedText() == expanded, "Next form");
	}
	doc->undo();
	check(doc->getText().ends_with(LR"(\fr\{d\,dx\}(sin(x\sup\{2\})))"), "Formula undo failed");

	select(LR"(\fr\{d\,dx\}(x*x))");
	derivative("Product rule");
	derivative("Square chain rule");
	control.applyFormula(derivative("Derivative of x squared"), 2);
	check(doc->getSelectedText() == L"2*x", "Failed to recognize a square inside a derivative");
	check(!lookup(actions, "DirectOnly.mdoc", "Direct"), "Rule leaked into unrelated formula file");
	select(LR"(\fr\{d\,dx\}(x\sup\{2\}))");
	requireFormula("DirectOnly.mdoc", "Direct");
	derivative("Derivative of x squared");
	select(LR"(\fr\{d\,dx\}((0+x)*1))");
	derivative("Derivative of x");
	select(LR"(\fr\{d\,dx\}(x*exp(x)))");
	derivative("Product rule");
	select(LR"(\fr\{d\,dx\}(cos(2*x)))");
	derivative("Cosine chain rule");
	select(LR"(\fr\{d\,dx\}(2*x))");
	control.applyFormula(derivative("Factor out two"), 2);
	check(doc->getSelectedText() == LR"(2*\fr\{d\,dx\}(x))", "Wrong constant multiple");
	select(LR"(\fr\{d\,dx\}(1))");
	control.applyFormula(derivative("Derivative of one"), 2);
	check(doc->getSelectedText() == L"0", "Wrong derivative of one");
	select(LR"(\fr\{d\,dx\}(exp(x\sup\{3\})))");
	derivative("Exponential chain rule");
	select(LR"(\fr\{d\,dx\}(x\sup\{3\}))");
	derivative("Cube chain rule");
	select(LR"(\fr\{d\,dx\}(sin(x)-exp(x)))");
	derivative("Difference rule");
	select(LR"(\fr\{d\,dx\}(\fr\{sin(x)\,1+x\sup\{2\}\}))");
	derivative("Quotient rule");
	select(LR"(\fr\{d\,dx\}(x*sin(x))+\fr\{d\,dx\}(exp(x)))");
	auto* sum = derivative("Sum rule");
	check(sum->matchedPart() == 2, "Reverse sum rule");
	control.applyFormula(sum, 1);
	// Commutativity permits either order under the derivative.
	check(doc->getSelectedText() == LR"(\fr\{d\,dx\}(x*sin(x)+exp(x)))" ||
		doc->getSelectedText() == LR"(\fr\{d\,dx\}(exp(x)+x*sin(x)))", "Lost derivative grouping");

	select(definite(L"0", L"1", L"x*x"));
	integral("Integral of x squared");
	control.applyFormula(integral("Unit interval moment"), 2);
	check(doc->getSelectedText() == LR"(\fr\{1\,3\})", "Wrong definite integral value");
	select(definite(L"a", L"b", L"cos(x)*sin(x)"));
	auto* product = integral("Sine times cosine");
	check(product->partsNum() == 3 && product->matchedPart() == 1, "Missing integral forms");
	control.applyFormula(product, 2);
	check(doc->getSelectedText() == LR"(\fr\{sin(b)\sup\{2\}-sin(a)\sup\{2\}\,2\})", "Wrong sine form");
	control.applyFormula(product, 3);
	check(doc->getSelectedText() == LR"(\fr\{cos(a)\sup\{2\}-cos(b)\sup\{2\}\,2\})", "Wrong cosine form");
	actions.update();
	check(integral("Sine times cosine")->matchedPart() == 3, "Reverse match");
	select(definite(L"a", L"b", L"x"));
	integral("Integral of x");
	select(definite(L"a", L"b", L"sin(x)+exp(x)"));
	integral("Split a sum");
	select(definite(L"a", L"b", L"sin(x)"));
	integral("Integral of sine");
	select(definite(L"0", L"b", L"cos(x)"));
	integral("Integral of cosine");
	select(definite(L"a", L"b", L"exp(x)"));
	integral("Integral of exp");
	select(definite(L"0", L"b", L"c*cos(x)"));
	control.applyFormula(integral("Constant factor"), 2);
	check(doc->getSelectedText() == L"c*\\ft\\\u222b\\{b\\,0\\}cos(x)dx", "Wrong integral factor");
	select(definite(L"a", L"b", L"x*x"));
	check(!lookup(actions, "Integrals.mdoc", "Constant factor"), "Bound variable escaped its scope");
	select(L"x*" + definite(L"a", L"b", L"x"));
	check(!lookup(actions, "Integrals.mdoc", "Constant factor"), "Free variable captured by integral");

	select(LR"(cos(x)\sup\{2\}+sin(x)\sup\{2\})");
	auto* identity = trig("Pythagorean identity");
	check(identity->parameters().empty(), "Known angle unexpectedly requires input");
	control.applyFormula(identity, 2);
	check(doc->getSelectedText() == L"1", "Failed to commute sum");
	// Reopen on the constant side. The previous substitution is no longer available.
	actions.update();
	identity = trig("Pythagorean identity");
	check(identity->matchedPart() == 2 && identity->parameters().size() == 1, "Missing reverse identity");
	check(!control.applyFormula(identity, 1).isEmpty() && doc->getSelectedText() == L"1",
		"Missing angle changed the document");
	check(control.applyFormula(identity, 1, {{"u", "a+b"}}).isEmpty() &&
		doc->getSelectedText() == LR"(sin(a+b)\sup\{2\}+cos(a+b)\sup\{2\})", "Repeated angle substitution");
	doc->undo();
	check(doc->getText().ends_with(L"\n1"), "Reverse identity undo failed");
	select(L"1", L"1 : Real\n2 : Real\nx : Real\nv : Vec 2");
	identity = trig("Pythagorean identity");
	check(!control.applyFormula(identity, 1, {{"u", "v"}}).isEmpty() && doc->getSelectedText() == L"1",
		"Accepted a vector angle");
	{
		QQuickView view;
		openMenu(view);
		auto* label = findItem(view.rootObject(), "u : Real");
		auto* name = findItem(view.rootObject(), "Pythagorean identity");
		check(label && name, "Missing angle input in actions list");
		auto* editor = label->parentItem()->property("editor").value<QQuickItem*>();
		check(editor && QMetaObject::invokeMethod(name, "click") && doc->getSelectedText() == L"1",
			"Empty angle changed selection");
		check(view.activeFocusItem() == editor, "Empty input did not receive focus");
		auto key = [&](int code, const QString& text) {
			QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier, text);
			QKeyEvent release(QEvent::KeyRelease, code, Qt::NoModifier, text);
			QCoreApplication::sendEvent(&view, &press);
			QCoreApplication::sendEvent(&view, &release);
		};
		key(Qt::Key_X, "x");
		key(Qt::Key_Return, "\r");
		check(doc->getSelectedText() == LR"(sin(x)\sup\{2\}+cos(x)\sup\{2\})", "Entering an angle failed");
		check(QMetaObject::invokeMethod(name, "click") && doc->getSelectedText() == L"1",
			"Failed to switch back to constant");
	}
	select(L"cos(x)*sin(x)");
	trig("Sine times cosine");
	select(L"sin(2*x)");
	trig("Double angle");
	select(LR"(cos(x)\sup\{2\})");
	trig("Cosine power reduction");
	select(L"sin(x)*sin(x)");
	trig("Sine power reduction");
	select(L"sin(x)*sin(a)");
	check(!lookup(actions, "Trigonometry.mdoc", "Sine power reduction"), "Nonlinear rule matched distinct terms");

	select(L"0+1");
	requireFormula("DirectOnly.mdoc", "Ground");
	select(L"0");
	auto* zero = requireFormula("DirectOnly.mdoc", "Zero factors");
	check(zero->matchedPart() == 2 && zero->parameters().size() == 2, "Missing middle form match");
	check(control.applyFormula(zero, 1, {{"x", "a"}}).isEmpty() && doc->getSelectedText() == L"0*a",
		"First form should only require x");
	check(control.applyFormula(zero, 3, {{"y", "b"}}).isEmpty() && doc->getSelectedText() == L"b*0",
		"Last form should only require y");
	select(L"0*a");
	zero = requireFormula("DirectOnly.mdoc", "Zero factors");
	check(zero->parameters().size() == 1 && control.applyFormula(zero, 2).isEmpty() &&
		doc->getSelectedText() == L"0", "Unrelated parameter blocked a complete form");
	check(control.applyFormula(zero, 1, {{"x", "b"}}).isEmpty() && doc->getSelectedText() == L"0*a",
		"Parameter input overwrote a matched variable");
	select(L"a+x");
	auto* literal = requireFormula("DirectOnly.mdoc", "Literal x");
	check(literal->matchedPart() == 1, "Literal x treated as a variable");
	control.applyFormula(literal, 2);
	check(doc->getSelectedText() == L"x+a", "Substitution changed literal x");
	select(L"a+b");
	check(!lookup(actions, "DirectOnly.mdoc", "Literal x"), "Literal matched any real atom");
	select(LR"(\fr\{d\,dx\}(x*x))", L"x : Real");
	control.applyFormula(derivative("Derivative of x squared"), 2);
	check(doc->getSelectedText() == LR"(\tp\{Real\,2\}*x)", "Lost type of undeclared literal");
	select(LR"(\fr\{d\,dx\}((x+a)*exp(x)))");
	control.applyFormula(derivative("Product rule"), 2);
	check(doc->getSelectedText().find(L"(x+a)") != std::wstring::npos ||
		doc->getSelectedText().find(L"(a+x)") != std::wstring::npos, "Lost grouping in formatted expression");

	// Live declarations change the applicable parsers without compiling.
	select(L"a+x", L"a : Vec 2\nx : Vec 2");
	check(!lookup(actions, "DirectOnly.mdoc", "Literal x"), "Stale real declarations");
	check(control.annotateTypes("lib/Vectors.mdoc") && doc->getSelectedText().starts_with(LR"(\tp\{Vec 2\,\trm\2\{vectorAdd)"),
		"Live vector declarations not used");
	select(L"a+x", L"a : Real\nx : Real\n$Import\nmissing.mdoc");
	check(lookup(actions, "DirectOnly.mdoc", "Literal x"), "Working document imports should be ignored");

	auto invalid = [&](const QByteArray& data) {
		write(copy.filePath("Invalid.mdoc"), data);
		check(menu.compile().contains("Invalid.mdoc"), "Invalid pattern accepted");
	};
	invalid("$Functions\nx : Real");
	invalid("$Trs\nx : Real\nx+x=x");
	const QByteArray header = "$Formulas\n$ImportFunctions lib/Functions.mdoc\n$ImportTrs lib/Direct.mdoc\n";
	invalid(header + "x : Real\n$$Old syntax\nx=x");
	invalid(header + R"($$Missing type
\vr\uni\{x\}=\tp\{Real\,\vr\uni\{x\}\})");
	invalid(header + R"($$Bare use
\tp\{Real\,\vr\uni\{x\}\}=x)");
	invalid(header + R"($$Bare constant
\tp\{Real\,\vr\uni\{x\}\}+0=\tp\{Real\,\vr\uni\{x\}\})");
	invalid(header + R"($$Conflict
\tp\{Real\,\vr\uni\{x\}\}=\tp\{Vec 2\,\vr\uni\{x\}\})");
	write(copy.filePath("Invalid.mdoc"), "");
	write(copy.filePath("lib/Direct.mdoc"), R"($Trs
\tp\{Real\,\vr\uni\{x\}\}+\tp\{Real\,0\}=\tp\{Real\,\vr\uni\{x\}\}
)");
	check(menu.compile().isEmpty(), "Second rule set failed to compile");
	select(L"(x+0)*1");
	check(actions.simplifiers().size() == 2, "Expected two rule sets");
	{
		QQuickView view;
		openMenu(view);
		auto* button = findItem(view.rootObject(), "Simplify");
		check(button && QMetaObject::invokeMethod(button, "click"), "Cannot open the TRS chooser");
		QCoreApplication::processEvents();
		auto* direct = findItem(view.rootObject(), "lib/Direct.mdoc (lib/Functions.mdoc)");
		check(direct && QMetaObject::invokeMethod(direct, "click") && doc->getSelectedText() == L"x*1",
			"Combined unrelated rewrite systems");
	}
	write(copy.filePath("lib/Direct.mdoc"), "$Trs\n");
	write(copy.filePath("lib/Matching.mdoc"), R"($Trs
\tp\{Real\,\vr\uni\{x\}\}+\tp\{Real\,\vr\uni\{x\}\}=sin(\tp\{Real\,\vr\uni\{y\}\}))");
	check(menu.compile().contains("Unbound variable"), "Accepted an unbound rewrite variable");
	write(copy.filePath("lib/Matching.mdoc"), "$Trs\n$Import lib/Direct.mdoc");
	check(!menu.compile().isEmpty(), "Allowed imports in a TRS file");
	select(LR"(\fr\{d\,dx\}(x*x))");
	derivative("Derivative of x squared");
	write(copy.filePath("lib/Matching.mdoc"), R"($Trs
\tp\{Real\,1\}*\tp\{Real\,\vr\uni\{x\}\}=\tp\{Real\,\vr\uni\{x\}\}*\tp\{Real\,1\}
\tp\{Real\,\vr\uni\{x\}\}*\tp\{Real\,1\}=\tp\{Real\,\vr\uni\{x\}\}+\tp\{Real\,0\}
\tp\{Real\,\vr\uni\{x\}\}+\tp\{Real\,0\}=\tp\{Real\,1\}*\tp\{Real\,\vr\uni\{x\}\})");
	check(menu.compile().isEmpty(), "Cyclic TRS failed to compile");
	select(LR"(\fr\{d\,dx\}(1*x))");
	derivative("Sum rule");
	check(!lookup(actions, "Derivatives.mdoc", "Derivative of x"), "False match with cyclic rules");
	write(copy.filePath("lib/Matching.mdoc"), "$Trs\n");
	check(menu.compile().isEmpty(), "Recompile failed");
	actions.update();
	check(actions.simplifiers().isEmpty(), "Empty rule set still offered for simplification");
	check(!lookup(actions, "Derivatives.mdoc", "Sum rule"), "Old rule survived recompile");
	write(copy.filePath("lib/Vectors.mdoc"), "$Functions\n$Import lib/Direct.mdoc");
	check(!menu.compile().isEmpty(), "Allowed imports in a functions file");
	model.setCurrentFolder(copy.filePath("lib"));
	check(actions.functionFiles().isEmpty(), "Old project still active");
	AppGlobal::appMod = nullptr;
	std::cout << "Project compilation, live variables, annotation, simplification and TRS formula actions passed\n";
	return 0;
}
catch (const std::exception& e)
{
	std::cerr << e.what() << '\n';
	return 1;
}
