/* Copyright (C) 2026-2027 Stefan-Mihai MOGA
This file is part of TurboPy application developed by Stefan-Mihai MOGA.
TurboPy is an Integrated Development Environment for Python!

TurboPy is free software: you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the Open
Source Initiative, either version 3 of the License, or any later version.

TurboPy is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License along with
TurboPy. If not, see <http://www.opensource.org/licenses/gpl-3.0.html>*/

// TurboPy.cpp : Defines the class behaviors for the application.
//

#include "pch.h"
#include "TurboPy.h"
#include "MainFrame.h"

#include "ChildFrame.h"
#include "TurboPyDoc.h"
#include "TurboPyView.h"

#include "VersionInfo.h"
#include "HLinkCtrl.h"
#include <atlbase.h>
#include <shlobj.h>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	bool RegisterPyFileType()
	{
		const DWORD dwCapacity = 32768;
		CString strModulePath;
		const DWORD dwLength = GetModuleFileName(nullptr, strModulePath.GetBuffer(dwCapacity), dwCapacity);
		strModulePath.ReleaseBuffer(dwLength < dwCapacity ? static_cast<int>(dwLength) : 0);
		if (dwLength == 0 || dwLength >= dwCapacity)
			return false;

		CString strCommand;
		strCommand.Format(_T("\"%s\" \"%%1\""), strModulePath.GetString());

		ATL::CRegKey key;
		if (key.Create(HKEY_CURRENT_USER, _T("Software\\Classes\\TurboPy.Document")) != ERROR_SUCCESS ||
			key.SetStringValue(nullptr, _T("TurboPy Document")) != ERROR_SUCCESS)
			return false;
		key.Close();
		if (key.Create(HKEY_CURRENT_USER, _T("Software\\Classes\\TurboPy.Document\\shell\\open\\command")) != ERROR_SUCCESS ||
			key.SetStringValue(nullptr, strCommand) != ERROR_SUCCESS)
			return false;
		key.Close();
		if (key.Create(HKEY_CURRENT_USER, _T("Software\\Classes\\.py\\OpenWithProgids")) != ERROR_SUCCESS ||
			RegSetValueEx(key, _T("TurboPy.Document"), 0, REG_NONE, nullptr, 0) != ERROR_SUCCESS)
			return false;
		key.Close();

		// "Open with TurboPy" contextual shell menu for PY files
		if (key.Create(HKEY_CURRENT_USER, _T("Software\\Classes\\SystemFileAssociations\\.py\\shell\\TurboPy")) != ERROR_SUCCESS ||
			key.SetStringValue(nullptr, _T("Open with TurboPy")) != ERROR_SUCCESS ||
			key.SetStringValue(_T("MUIVerb"), _T("Open with TurboPy")) != ERROR_SUCCESS ||
			key.SetStringValue(_T("Icon"), strModulePath) != ERROR_SUCCESS)
			return false;
		key.Close();
		if (key.Create(HKEY_CURRENT_USER, _T("Software\\Classes\\SystemFileAssociations\\.py\\shell\\TurboPy\\command")) != ERROR_SUCCESS ||
			key.SetStringValue(nullptr, strCommand) != ERROR_SUCCESS)
			return false;
		key.Close();

		TCHAR szAssociation[256];
		DWORD dwSize = sizeof(szAssociation);
		const LSTATUS associationStatus = RegGetValue(HKEY_CLASSES_ROOT, _T(".py"), nullptr,
			RRF_RT_REG_SZ, nullptr, szAssociation, &dwSize);
		ATL::CRegKey userChoice;
		const LSTATUS choiceStatus = userChoice.Open(HKEY_CURRENT_USER,
			_T("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\.py\\UserChoice"), KEY_READ);
		if ((associationStatus == ERROR_FILE_NOT_FOUND ||
			(associationStatus == ERROR_SUCCESS && szAssociation[0] == _T('\0'))) &&
			(choiceStatus == ERROR_FILE_NOT_FOUND || choiceStatus == ERROR_PATH_NOT_FOUND))
		{
			if (key.Create(HKEY_CURRENT_USER, _T("Software\\Classes\\.py")) != ERROR_SUCCESS ||
				key.SetStringValue(nullptr, _T("TurboPy.Document")) != ERROR_SUCCESS)
				return false;
		}
		else if ((associationStatus != ERROR_SUCCESS && associationStatus != ERROR_MORE_DATA &&
			associationStatus != ERROR_FILE_NOT_FOUND) ||
			(choiceStatus != ERROR_SUCCESS && choiceStatus != ERROR_FILE_NOT_FOUND && choiceStatus != ERROR_PATH_NOT_FOUND))
			return false;

		SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
		return true;
	}
}

// CTurboPyApp

BEGIN_MESSAGE_MAP(CTurboPyApp, CWinAppEx)
	ON_COMMAND(ID_APP_ABOUT, &CTurboPyApp::OnAppAbout)
	// Standard file based document commands
	ON_COMMAND(ID_FILE_NEW, &CWinAppEx::OnFileNew)
	ON_COMMAND(ID_FILE_OPEN, &CWinAppEx::OnFileOpen)
	// Standard print setup command
	ON_COMMAND(ID_FILE_PRINT_SETUP, &CWinAppEx::OnFilePrintSetup)
END_MESSAGE_MAP()

// CTurboPyApp construction

CTurboPyApp::CTurboPyApp() noexcept : m_pCreateLexer{ nullptr },
	m_hScintilla{ nullptr },
	m_hLexilla{ nullptr },
	m_pInstanceChecker(_T("TurboPy"))
{
	m_bHiColorIcons = TRUE;


	// support Restart Manager
	m_dwRestartManagerSupportFlags = AFX_RESTART_MANAGER_SUPPORT_ALL_ASPECTS;
#ifdef _MANAGED
	// If the application is built using Common Language Runtime support (/clr):
	//     1) This additional setting is needed for Restart Manager support to work properly.
	//     2) In your project, you must add a reference to System.Windows.Forms in order to build.
	System::Windows::Forms::Application::SetUnhandledExceptionMode(System::Windows::Forms::UnhandledExceptionMode::ThrowException);
#endif

	// TODO: replace application ID string below with unique ID string; recommended
	// format for string is CompanyName.ProductName.SubProduct.VersionInformation
	SetAppID(_T("TurboPy.AppID.NoVersion"));

	// TODO: add construction code here,
	// Place all significant initialization in InitInstance
}

// The one and only CTurboPyApp object

CTurboPyApp theApp;

// CTurboPyApp initialization

CString CTurboPyApp::GetModuleFileName(_Inout_opt_ DWORD* pdwLastError)
{
	CString sModuleFileName;
	DWORD dwSize{ _MAX_PATH };
	while (true)
	{
		TCHAR* pszModuleFileName{ sModuleFileName.GetBuffer(dwSize) };
		const DWORD dwResult{ ::GetModuleFileName(nullptr, pszModuleFileName, dwSize) };
		if (dwResult == 0)
		{
			if (pdwLastError != nullptr)
				*pdwLastError = GetLastError();
			sModuleFileName.ReleaseBuffer(0);
			return CString{};
		}
		else if (dwResult < dwSize)
		{
			if (pdwLastError != nullptr)
				*pdwLastError = ERROR_SUCCESS;
			sModuleFileName.ReleaseBuffer(dwResult);
			return sModuleFileName;
		}
		else if (dwResult == dwSize)
		{
			sModuleFileName.ReleaseBuffer(0);
			dwSize *= 2;
		}
	}
}

HMODULE CTurboPyApp::LoadLibraryFromApplicationDirectory(_In_z_ LPCTSTR lpFileName)
{
	//Get the Application directory
	CString sFullPath{ GetModuleFileName() };
	if (sFullPath.IsEmpty())
#pragma warning(suppress: 26487)
		return nullptr;

	//Form the new path
	std::filesystem::path path{ sFullPath.GetString() };
	std::filesystem::path DLLPath{ lpFileName };
	path.replace_filename(DLLPath.filename());

	//Delegate to LoadLibrary
#pragma warning(suppress: 26487)
	return LoadLibraryW(path.c_str());
}

BOOL CTurboPyApp::InitInstance()
{
	// InitCommonControlsEx() is required on Windows XP if an application
	// manifest specifies use of ComCtl32.dll version 6 or later to enable
	// visual styles.  Otherwise, any window creation will fail.
	INITCOMMONCONTROLSEX InitCtrls;
	InitCtrls.dwSize = sizeof(InitCtrls);
	// Set this to include all the common control classes you want to use
	// in your application.
	InitCtrls.dwICC = ICC_WIN95_CLASSES;
	InitCommonControlsEx(&InitCtrls);

	// Load the Scintilla \ Lexilla dlls
	CString sLexillaDLL;
	sLexillaDLL.Format(_T("%s%s"), _T(LEXILLA_LIB), _T(LEXILLA_EXTENSION));
	m_hLexilla = LoadLibraryFromApplicationDirectory(sLexillaDLL);
	if (m_hLexilla == nullptr)
	{
		CString sMsg;
		sMsg.Format(_T("%s is not installed, Please built the Scintilla '%s' and copy it into this application's directory"), sLexillaDLL.GetString(), sLexillaDLL.GetString());
		AfxMessageBox(sMsg);
		return FALSE;
	}
	m_hScintilla = LoadLibraryFromApplicationDirectory(_T("Scintilla.dll"));
	if (m_hScintilla == nullptr)
	{
		AfxMessageBox(_T("Scintilla DLL is not installed, Please built the Scintilla 'Scintilla.dll' and copy it into this application's directory"));
		return FALSE;
	}
	// Get the CreateLexer function pointer from Lexilla
#pragma warning(suppress: 26490)
	m_pCreateLexer = reinterpret_cast<Lexilla::CreateLexerFn>(GetProcAddress(m_hLexilla, LEXILLA_CREATELEXER));
	if (m_pCreateLexer == nullptr)
	{
		AfxMessageBox(_T("Could not find the Lexilla CreateLexer function"));
		return FALSE;
	}

	CWinAppEx::InitInstance();

	// Initialize OLE libraries
	if (!AfxOleInit())
	{
		AfxMessageBox(IDP_OLE_INIT_FAILED);
		return FALSE;
	}

	AfxEnableControlContainer();

	EnableTaskbarInteraction();

	// AfxInitRichEdit2() is required to use RichEdit control
	AfxInitRichEdit2();

	// Check for the previous instance as soon as possible
	if (m_pInstanceChecker.PreviousInstanceRunning())
	{
		CCommandLineInfo cmdInfo;
		ParseCommandLine(cmdInfo);

		if (cmdInfo.m_strFileName.IsEmpty())
			AfxMessageBox(_T("Previous version detected, will now restore it..."), MB_OK | MB_ICONINFORMATION);
		m_pInstanceChecker.ActivatePreviousInstance(cmdInfo.m_strFileName);
		return FALSE;
	}

	// Standard initialization
	// If you are not using these features and wish to reduce the size
	// of your final executable, you should remove from the following
	// the specific initialization routines you do not need
	// Change the registry key under which our settings are stored
	// TODO: You should modify this string to be something appropriate
	// such as the name of your company or organization
	SetRegistryKey(_T("Mihai Moga"));
	LoadStdProfileSettings(10);  // Load standard INI file options (including MRU)

	InitContextMenuManager();
	InitShellManager();

	InitKeyboardManager();

	InitTooltipManager();
	CMFCToolTipInfo ttParams;
	ttParams.m_bVislManagerTheme = TRUE;
	theApp.GetTooltipManager()->SetTooltipParams(AFX_TOOLTIP_TYPE_ALL,
		RUNTIME_CLASS(CMFCToolTipCtrl), &ttParams);

	// Register the application's document templates.  Document templates
	//  serve as the connection between documents, frame windows and views
	CMultiDocTemplate* pDocTemplate;
	pDocTemplate = new CMultiDocTemplate(IDR_TurboPyTYPE,
		RUNTIME_CLASS(CTurboPyDoc),
		RUNTIME_CLASS(CChildFrame), // custom MDI child frame
		RUNTIME_CLASS(CTurboPyView));
	if (!pDocTemplate)
		return FALSE;
	AddDocTemplate(pDocTemplate);

	// create main MDI Frame window
	CMainFrame* pMainFrame = new CMainFrame;
	if (!pMainFrame || !pMainFrame->LoadFrame(IDR_MAINFRAME))
	{
		delete pMainFrame;
		return FALSE;
	}
	m_pMainWnd = pMainFrame;

	// call DragAcceptFiles only if there's a suffix
	//  In an MDI app, this should occur immediately after setting m_pMainWnd
	// Enable drag/drop open
	m_pMainWnd->DragAcceptFiles();

	// Parse command line for standard shell commands, DDE, file open
	CCommandLineInfo cmdInfo;
	ParseCommandLine(cmdInfo);

	// Enable DDE Execute open
	EnableShellOpen();
	const bool bPyRegistered = GetProfileInt(_T("FileAssociations"), _T("PyRegistered"), 0) != 0;
	ATL::CRegKey shellKey;
	const bool bShellMenuRegistered = (shellKey.Open(HKEY_CURRENT_USER,
		_T("Software\\Classes\\SystemFileAssociations\\.py\\shell\\TurboPy"), KEY_READ) == ERROR_SUCCESS);
	if ((!bPyRegistered || !bShellMenuRegistered) && RegisterPyFileType())
		WriteProfileInt(_T("FileAssociations"), _T("PyRegistered"), 1);

	// Dispatch commands specified on the command line.  Will return FALSE if
	// app was launched with /RegServer, /Register, /Unregserver or /Unregister.
	if (!ProcessShellCommand(cmdInfo))
		return FALSE;

	// Restore previously open documents when no file was specified on the command line
	if (cmdInfo.m_nShellCommand == CCommandLineInfo::FileNew)
	{
		for (INT_PTR i = 0; i < m_arrSessionFiles.GetCount(); ++i)
		{
			if (std::filesystem::exists(m_arrSessionFiles[i].GetString()))
				OpenDocumentFile(m_arrSessionFiles[i]);
		}
		m_arrSessionFiles.RemoveAll();
	}

	// The main window has been initialized, so show and update it
	pMainFrame->ShowWindow(m_nCmdShow);
	pMainFrame->UpdateWindow();
	// pMainFrame->MoveWindow(CRect(0, 0, 814, 607));
	// pMainFrame->CenterWindow();

	// If this is the first instance of our App then track it so any other instances can find us
	m_pInstanceChecker.TrackFirstInstanceRunning(m_pMainWnd->GetSafeHwnd());

	return TRUE;
}

int CTurboPyApp::ExitInstance()
{
	//TODO: handle additional resources you may have added

  //Unload the Scintilla \ Lexilla dlls
	if (m_hScintilla != nullptr)
	{
		FreeLibrary(m_hScintilla);
		m_hScintilla = nullptr;
	}
	if (m_hLexilla != nullptr)
	{
		FreeLibrary(m_hLexilla);
		m_hLexilla = nullptr;
	}

	AfxOleTerm(FALSE);

	return CWinAppEx::ExitInstance();
}

// CTurboPyApp message handlers

// CAboutDlg dialog used for App About

class CAboutDlg : public CDialogEx
{
public:
	CAboutDlg();

	// Dialog Data
	enum { IDD = IDD_ABOUTBOX };

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support

	// Implementation
public:
	virtual BOOL OnInitDialog();
	afx_msg void OnDestroy();

protected:
	CStatic m_ctrlVersion;
	CEdit m_ctrlWarning;
	CVersionInfo m_pVersionInfo;
	CHLinkCtrl m_ctrlWebsite;
	CHLinkCtrl m_ctrlEmail;
	CHLinkCtrl m_ctrlContributors;

	DECLARE_MESSAGE_MAP()
};

CAboutDlg::CAboutDlg() : CDialogEx(CAboutDlg::IDD)
{}

void CAboutDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_VERSION, m_ctrlVersion);
	DDX_Control(pDX, IDC_WARNING, m_ctrlWarning);
	DDX_Control(pDX, IDC_WEBSITE, m_ctrlWebsite);
	DDX_Control(pDX, IDC_EMAIL, m_ctrlEmail);
	DDX_Control(pDX, IDC_CONTRIBUTORS, m_ctrlContributors);
}

BEGIN_MESSAGE_MAP(CAboutDlg, CDialogEx)
	ON_WM_DESTROY()
END_MESSAGE_MAP()

CString GetModuleFileName(_Inout_opt_ DWORD* pdwLastError = nullptr)
{
	CString strModuleFileName;
	DWORD dwSize{ _MAX_PATH };
	while (true)
	{
		TCHAR* pszModuleFileName{ strModuleFileName.GetBuffer(dwSize) };
		const DWORD dwResult{ ::GetModuleFileName(nullptr, pszModuleFileName, dwSize) };
		if (dwResult == 0)
		{
			if (pdwLastError != nullptr)
				*pdwLastError = GetLastError();
			strModuleFileName.ReleaseBuffer(0);
			return CString{};
		}
		else if (dwResult < dwSize)
		{
			if (pdwLastError != nullptr)
				*pdwLastError = ERROR_SUCCESS;
			strModuleFileName.ReleaseBuffer(dwResult);
			return strModuleFileName;
		}
		else if (dwResult == dwSize)
		{
			strModuleFileName.ReleaseBuffer(0);
			dwSize *= 2;
		}
	}
}

BOOL CAboutDlg::OnInitDialog()
{
	CDialog::OnInitDialog();

	CString strFullPath{ GetModuleFileName() };
	if (strFullPath.IsEmpty())
#pragma warning(suppress: 26487)
		return FALSE;

	if (m_pVersionInfo.Load(strFullPath.GetString()))
	{
		CString strName = m_pVersionInfo.GetProductName().c_str();
		CString strVersion = m_pVersionInfo.GetProductVersionAsString().c_str();
		strVersion.Replace(_T(" "), _T(""));
		strVersion.Replace(_T(","), _T("."));
		const int nFirst = strVersion.Find(_T('.'));
		const int nSecond = strVersion.Find(_T('.'), nFirst + 1);
		strVersion.Truncate(nSecond);
		if (nSecond == (nFirst + 2))
			strVersion.Insert(nFirst + 1, _T("0"));
#if _WIN32 || _WIN64
#if _WIN64
		m_ctrlVersion.SetWindowText(strName + _T(" version ") + strVersion + _T(" (64-bit)"));
#else
		m_ctrlVersion.SetWindowText(strName + _T(" version ") + strVersion + _T(" (32-bit)"));
#endif
#endif
	}

	m_ctrlWarning.SetWindowText(_T("This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with this program. If not, see <https://www.gnu.org/licenses/>."));

	m_ctrlWebsite.SetHyperLink(_T("https://www.moga.doctor/"));
	m_ctrlEmail.SetHyperLink(_T("mailto:stefan-mihai@moga.doctor"));
	m_ctrlContributors.SetHyperLink(_T("https://github.com/mihaimoga/TurboPy/graphs/contributors"));

	return TRUE;  // return TRUE unless you set the focus to a control
	// EXCEPTION: OCX Property Pages should return FALSE
}

void CAboutDlg::OnDestroy()
{
	CDialogEx::OnDestroy();
}

// App command to run the dialog
void CTurboPyApp::OnAppAbout()
{
	CAboutDlg aboutDlg;
	aboutDlg.DoModal();
}

// CTurboPyApp customization load/save methods

void CTurboPyApp::PreLoadState()
{
	BOOL bNameValid;
	CString strName;
	bNameValid = strName.LoadString(IDS_EDIT_MENU);
	ASSERT(bNameValid);
	GetContextMenuManager()->AddMenu(strName, IDR_POPUP_EDIT);
	bNameValid = strName.LoadString(IDS_EXPLORER);
	ASSERT(bNameValid);
	GetContextMenuManager()->AddMenu(strName, IDR_POPUP_EXPLORER);
}

void CTurboPyApp::LoadCustomState()
{
	m_arrSessionFiles.RemoveAll();
	const int nCount = GetProfileInt(_T("Session"), _T("Count"), 0);
	for (int i = 0; i < nCount; ++i)
	{
		CString strKey;
		strKey.Format(_T("File%d"), i);
		const CString strPath = GetProfileString(_T("Session"), strKey);
		if (!strPath.IsEmpty())
			m_arrSessionFiles.Add(strPath);
	}
}

void CTurboPyApp::SaveCustomState()
{
	// Collect paths of all open documents
	CStringArray arrFiles;
	POSITION posTemplate = GetFirstDocTemplatePosition();
	while (posTemplate != nullptr)
	{
		CDocTemplate* pTemplate = GetNextDocTemplate(posTemplate);
		POSITION posDoc = pTemplate->GetFirstDocPosition();
		while (posDoc != nullptr)
		{
			CDocument* pDoc = pTemplate->GetNextDoc(posDoc);
			const CString strPath = pDoc->GetPathName();
			if (!strPath.IsEmpty())
				arrFiles.Add(strPath);
		}
	}

	// Write session to registry
	const int nCount = static_cast<int>(arrFiles.GetCount());
	WriteProfileInt(_T("Session"), _T("Count"), nCount);
	for (int i = 0; i < nCount; ++i)
	{
		CString strKey;
		strKey.Format(_T("File%d"), i);
		WriteProfileString(_T("Session"), strKey, arrFiles[i]);
	}
}

// CTurboPyApp message handlers
